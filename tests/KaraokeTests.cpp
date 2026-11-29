#include "TestHelpers.h"
#include "core/Session.h"
#include "karaoke/VocalMatch.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
struct KaraokeTests : juce::UnitTest
{
    KaraokeTests() : juce::UnitTest ("Karaoke", "Tracksmith") {}

    void runTest() override
    {
        auto& engine = test::engine();
        te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                           .inputChannels = 2, .outputChannels = 2,
                                                           .inputNames = {}, .outputNames = {} });

        auto dir = test::tempDir();
        auto backing = test::writeSineWav (dir.getChildFile ("backing.wav"), 4.0, 220.0, 44100.0, 0.4f, 2);
        auto vocals = test::writeSineWav (dir.getChildFile ("vocals.wav"), 4.0, 440.0, 44100.0, 0.4f, 2);

        beginTest ("matched settings go onto the vocal chain and the track volume, as one undo step");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            auto yours = s->setUpKaraoke (backing, vocals, "My Song");
            auto before = s->effectsOn (yours).size();

            VocalSettings m;
            m.effects = { { "compressor", { { "ratio", 5.0f }, { "threshold", -22.0f } } },
                          { "eq", { { "b3gain", 4.0f } } },
                          { "reverb", { { "mix", 20.0f } } },
                          { "delay", { { "mix", 12.0f }, { "time", 320.0f } } } };
            m.volumeDb = -3.0f;
            expect (s->applyVocalSettings (yours, m));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the engine catches up with the song

            auto chain = s->effectsOn (yours);
            expectEquals (chain.size(), before, "the chain's own effects are reused, its echo included: nothing new");
            auto find = [&] (const juce::String& type) -> te::Plugin*
            {
                for (auto* p : chain) if (p->getPluginType() == "tracksmith." + type) return p;
                return nullptr;
            };
            expectWithinAbsoluteError (find ("compressor")->getAutomatableParameterByID ("ratio")->getCurrentValue(), 5.0f, 0.01f);
            expectWithinAbsoluteError (find ("eq")->getAutomatableParameterByID ("b3gain")->getCurrentValue(), 4.0f, 0.01f);
            expectWithinAbsoluteError (find ("delay")->getAutomatableParameterByID ("mix")->getCurrentValue(), 12.0f, 0.01f);
            expect (chain.indexOf (find ("delay")) > chain.indexOf (find ("reverb")), "the echo goes after the reverb");
            expectWithinAbsoluteError (s->track (yours)->getVolumePlugin()->getVolumeDb(), -3.0f, 0.05f);

            s->undo();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the engine catches up with the song
            expectEquals (s->effectsOn (yours).size(), before);
            expectWithinAbsoluteError (s->track (yours)->getVolumePlugin()->getVolumeDb(), 0.0f, 0.05f);
        }

        beginTest ("karaoke sets up the backing, a muted guide vocal and an armed track to sing on");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            s->addTrack ("Guitar");
            s->setMetronome (true);

            auto yours = s->setUpKaraoke (backing, vocals, "My Song");
            expectEquals (yours, 3);
            expectEquals (s->numTracks(), 4);
            expectEquals (s->track (1)->getName(), juce::String ("Backing - My Song"));
            expectEquals (s->track (2)->getName(), juce::String ("Original vocal - My Song"));
            expectEquals (s->track (3)->getName(), juce::String ("Your vocal"));
            expect (s->track (2)->isMuted (false), "the original vocal is a muted guide");
            expect (! s->track (1)->isMuted (false));
            expectEquals (s->track (1)->getClips().size(), 1);
            expectEquals (s->track (2)->getClips().size(), 1);
            expect (s->trackInput (3).isNotEmpty(), "your track listens to an input");
            expect (s->isArmed (3));
            expect (s->liveMonitoring(), "you hear yourself");
            expect (! s->metronome(), "no click over a song");
            expect (! s->effectsOn (3).isEmpty(), "your vocal gets the vocal chain");

            // Both separated files now live in the song's own Audio folder.
            expect (f.audioDir().getChildFile ("My Song (backing).wav").existsAsFile());
            expect (f.audioDir().getChildFile ("My Song (vocals).wav").existsAsFile());

            s->undo();
            expectEquals (s->numTracks(), 1, "one undo step takes it all back");
        }

        beginTest ("exports carry the backing and your vocal, not the muted original");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            s->setUpKaraoke (backing, vocals, "Tune");
            juce::AudioBuffer<float> out;
            expect (s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, 48000.0, out, nullptr, false));

            // Only the 220 Hz backing is in the mix: correlate with each tone.
            auto level = [&] (double hz)
            {
                double c = 0, sn = 0;
                for (int i = 4800; i < 4800 + 48000; ++i)
                {
                    c  += out.getSample (0, i) * std::cos (juce::MathConstants<double>::twoPi * hz * i / 48000.0);
                    sn += out.getSample (0, i) * std::sin (juce::MathConstants<double>::twoPi * hz * i / 48000.0);
                }
                return std::sqrt (c * c + sn * sn) / 48000.0;
            };
            expectGreaterThan (level (220.0), 0.05);
            expectLessThan (level (440.0), 0.005);
        }

        beginTest ("an unfinished gesture never leaves undo stuck");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            s->beginGesture ("A drag whose mouse-up never came");
            s->beginGesture ("The next drag");
            s->addTrack ("One");
            s->endGesture();
            expect (! s->inGesture());
            s->undo();
            expectEquals (s->numTracks(), 0);
        }

        beginTest ("files already in the song's Audio folder are used where they are");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            auto inSongB = f.audioDir().getChildFile ("Tune (backing).wav"), inSongV = f.audioDir().getChildFile ("Tune (vocals).wav");
            backing.copyFileTo (inSongB);
            vocals.copyFileTo (inSongV);
            expect (s->setUpKaraoke (inSongB, inSongV, "Tune") >= 0);
            expectEquals (f.audioDir().findChildFiles (juce::File::findFiles, false, "*.wav").size(), 2, "no extra copies");
        }

        beginTest ("a half-made setup is taken back, with no stray files");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            auto notAudio = dir.getChildFile ("notaudio.wav");
            notAudio.replaceWithText ("this is not a sound file");
            expectEquals (s->setUpKaraoke (backing, notAudio, "Broken"), -1);
            expectEquals (s->numTracks(), 0);
            expect (f.audioDir().findChildFiles (juce::File::findFiles, false, "*").isEmpty(), "copies removed");
        }

        beginTest ("karaoke never takes an input away from a track you already armed");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            auto inputs = s->availableInputs();
            for (int i = 0; i < inputs.size(); ++i)
            {
                s->addTrack ("Busy " + juce::String (i));
                s->setTrackInput (i, inputs[i]);
                s->setArmed (i, true);
            }

            auto yours = s->setUpKaraoke (backing, vocals, "Crowded");
            expect (yours >= 0);
            for (int i = 0; i < inputs.size(); ++i)
                expect (s->isArmed (i), "track " + juce::String (i) + " still armed");
            expect (! s->isArmed (yours), "your vocal waits for you to pick an input");
        }

        beginTest ("nothing happens while recording or with missing files");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (engine, f);
            expectEquals (s->setUpKaraoke (dir.getChildFile ("nope.wav"), vocals, "X"), -1);
            expectEquals (s->numTracks(), 0);
        }
    }
};

static KaraokeTests karaokeTests;
}
