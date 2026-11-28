#include "TestHelpers.h"
#include "FakePluginFormat.h"
#include "core/Session.h"
#include "core/InputTap.h"
#include "core/PitchDetector.h"
#include "effects/Effect.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
/** Records through Tracktion's hosted (fake) audio device, so no real interface is needed. */
struct RecordingTests : juce::UnitTest
{
    RecordingTests() : juce::UnitTest ("Recording", "Tracksmith") {}

    static std::unique_ptr<Session> newSession()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return Session::open (test::engine(), f);
    }

    static juce::AudioBuffer<float> sine (int numChannels, int numSamples, double sampleRate)
    {
        juce::AudioBuffer<float> b (numChannels, numSamples);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sampleRate));

        return b;
    }

    void runTest() override
    {
        auto& engine = test::engine();
        te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                           .inputChannels = 2, .outputChannels = 2,
                                                           .inputNames = {}, .outputNames = {} });

        beginTest ("the tuner hears only the chosen input channel");
        {
            auto s = newSession();
            expectEquals (s->deviceChannelFor (s->availableInputs()[1]), 1);

            // Drive the tap's callback directly: device channels 0 and 2 active, 440 Hz on channel 2.
            juce::AudioDeviceManager unusedManager;
            InputTap tap (unusedManager);
            juce::BigInteger active;
            active.setBit (0);
            active.setBit (2);
            tap.setActiveChannels (active, 48000.0);

            juce::AudioBuffer<float> in (2, 512), out (2, 512);
            double phase = 0.0;
            auto feed = [&]
            {
                for (int b = 0; b < 20; ++b)
                {
                    in.clear();
                    for (int i = 0; i < 512; ++i, phase += 440.0 / 48000.0)
                        in.setSample (1, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * phase));
                    tap.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 512, {});
                }
            };

            tap.listenTo (2);
            feed();
            std::vector<float> got (4096);
            expectEquals (tap.readLatest (got.data(), (int) got.size()), (int) got.size());
            auto r = detectPitch (got.data(), (int) got.size(), 48000.0);
            expect (r.valid && r.note == "A" && r.octave == 4, r.note + juce::String (r.octave));

            tap.listenTo (0); // carried silence
            feed();
            expect (! detectPitch (got.data(), tap.readLatest (got.data(), (int) got.size()), 48000.0).valid);

            tap.listenTo (1); // not an active channel: nothing arrives
            feed();
            expectEquals (tap.readLatest (got.data(), (int) got.size()), 0);
        }

        beginTest ("inputs are listed");
        {
            auto s = newSession();
            auto inputs = s->availableInputs();
            logMessage ("Inputs: " + inputs.joinIntoString (", "));
            expect (inputs.size() >= 1);
        }

        beginTest ("input assignment and arming");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->addTrack ("Vocal");
            auto input = s->availableInputs()[0];

            s->setTrackInput (0, input);
            expectEquals (s->trackInput (0), input);
            expectEquals (s->trackInput (1), juce::String());

            s->setArmed (0, true);
            expect (s->isArmed (0));
            expect (! s->isArmed (1));
            s->setArmed (0, false);
            expect (! s->isArmed (0));

            s->setTrackInput (0, {});
            expectEquals (s->trackInput (0), juce::String());
        }

        beginTest ("recording writes a take into the Audio folder");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);

            int stoppedCalls = 0;
            s->onRecordingStopped = [&] { ++stoppedCalls; };

            s->toggleRecord();
            expect (s->isRecording());

            auto input = sine (2, 48000, 48000.0);
            player.process (input);

            s->toggleRecord();
            for (int i = 0; i < 50 && stoppedCalls == 0; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! s->isRecording());
            expectEquals (stoppedCalls, 1);

            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);

            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clips.getFirst()))
            {
                auto file = wc->getOriginalFile();
                expect (file.isAChildOf (s->folder().audioDir()), file.getFullPathName());
                auto info = test::readInfo (file);
                expectWithinAbsoluteError (info.seconds, 1.0, 0.05);
                expect (info.peak > 0.3f, juce::String (info.peak));
            }
        }

        beginTest ("each track reads the raw level of its own input, before any effect");
        {
            auto s = newSession();
            s->addTrack ("Vocal");
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->takeInputPeak (0);

            // The simulated interface shares one buffer for input and output, so the engine's output would
            // overwrite the input before it's measured; a real interface keeps them apart. Feed it directly.
            std::vector<float> socket1 (512, 0.0f), socket2 (512, 0.0f);
            socket1[10] = 0.99f;            // the vocal's input hits the top
            socket2[20] = 0.3f;             // the other socket is busy too
            const float* ins[] = { socket1.data(), socket2.data() };
            s->inputLevels().audioDeviceIOCallbackWithContext (ins, 2, nullptr, 0, 512, {});

            expectWithinAbsoluteError (s->takeInputPeak (0), 0.99f, 1.0e-4f);
            expectEquals (s->takeInputPeak (1), 0.0f, "a track with no input reads nothing");
        }

        beginTest ("a take that hit the top comes with advice, a clean one doesn't");
        {
            auto s = newSession();
            s->addTrack ("Vocal");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);

            juce::StringArray warnings;
            int stoppedCalls = 0;
            s->onTakeClipped = [&] (const juce::String& advice) { warnings.add (advice); };
            s->onRecordingStopped = [&] { ++stoppedCalls; };

            for (float gain : { 0.5f, 3.0f })
            {
                s->toggleRecord();
                auto input = sine (2, 48000, 48000.0);
                input.applyGain (gain * 2.0f);   // sine() is at half scale
                player.process (input);
                s->toggleRecord();

                for (int i = 0; i < 50 && stoppedCalls == 0; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

                stoppedCalls = 0;
                expectEquals (warnings.size(), gain > 1.0f ? 1 : 0);
            }

            expect (warnings[0].contains ("Mic level"));
        }

        beginTest ("device restarting mid-take keeps the take");
        {
            // What an unplug or an audio-settings change does to the device.
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);

            int stoppedCalls = 0;
            s->onRecordingStopped = [&] { ++stoppedCalls; };

            s->toggleRecord();
            auto input = sine (2, 48000, 48000.0);
            player.process (input);

            auto& dm = engine.getDeviceManager().deviceManager;
            dm.closeAudioDevice();
            dm.restartLastAudioDevice();

            for (int i = 0; i < 20; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            expect (! s->isRecording());
            expectEquals (stoppedCalls, 1);
            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);

            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clips.getFirst()))
            {
                expect (wc->getOriginalFile().existsAsFile(), "take file must still exist");
                expectWithinAbsoluteError (test::readInfo (wc->getOriginalFile()).seconds, 1.0, 0.1);
            }
        }

        beginTest ("each interface channel is its own mono input");
        {
            auto s = newSession();
            auto inputs = s->availableInputs();
            expectEquals (inputs.size(), 2, inputs.joinIntoString (", "));
        }

        beginTest ("seeking, deleting a track or changing its input is refused while recording");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->toggleRecord();
            auto in1 = sine (2, 24000, 48000.0);
            player.process (in1);

            s->setPosition (te::TimePosition::fromSeconds (10.0));
            s->deleteTrack (0);
            s->setTrackInput (0, {});
            s->setArmed (0, false);

            expect (s->isRecording(), "the take keeps going");
            expectEquals (s->numTracks(), 1);
            expectEquals (s->trackInput (0), s->availableInputs()[0]);

            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            expectEquals (s->track (0)->getClips().size(), 1);
        }

        beginTest ("only one armed track per input");
        {
            auto s = newSession();
            auto in = s->availableInputs();
            s->addTrack ("Guitar A");  s->setTrackInput (0, in[0]);
            s->addTrack ("Guitar B");  s->setTrackInput (1, in[0]);
            s->addTrack ("Vocal");     s->setTrackInput (2, in[1]);

            s->setArmed (0, true);
            s->setArmed (1, true);
            expect (! s->isArmed (0), "arming B on the same input disarms A");
            expect (s->isArmed (1));

            s->setArmed (2, true);
            expect (s->isArmed (1) && s->isArmed (2), "different inputs can be armed together");
        }

        beginTest ("hearing yourself is one switch for the whole song");
        {
            auto s = newSession();
            auto in = s->availableInputs();
            s->addTrack ("Guitar");  s->setTrackInput (0, in[0]);
            s->addTrack ("Vocal");   s->setTrackInput (1, in[1]);

            s->setLiveMonitoring (false);
            expect (! s->liveMonitoring());
            for (auto* d : engine.getDeviceManager().getWaveInputDevices())
                expect (d->getMonitorMode() == te::InputDevice::MonitorMode::off);

            s->setLiveMonitoring (true);
            expect (s->liveMonitoring());
            for (auto* d : engine.getDeviceManager().getWaveInputDevices())
                expect (d->getMonitorMode() == te::InputDevice::MonitorMode::automatic, "heard only while armed");
        }

        beginTest ("hearing yourself works with no tracks at all");
        {
            auto s = newSession();
            s->setLiveMonitoring (false);
            expect (s->directlyHeardInputs().isZero(), "off means silent");

            s->setLiveMonitoring (true);
            auto all = s->directlyHeardInputs().countNumberOfSetBits();
            expect (all >= 2, "every input is heard straight away: " + juce::String (all));

            // An armed track takes over its input (heard through the track's effects), the rest stay direct.
            auto in = s->availableInputs();
            s->addTrack ("Guitar");
            s->setTrackInput (0, in[0]);
            expectEquals (s->directlyHeardInputs().countNumberOfSetBits(), all, "an unarmed track doesn't take the input");
            s->setArmed (0, true);
            expectEquals (s->directlyHeardInputs().countNumberOfSetBits(), all - 1);
            s->setArmed (0, false);
            expectEquals (s->directlyHeardInputs().countNumberOfSetBits(), all);
            s->deleteTrack (0);
            expectEquals (s->directlyHeardInputs().countNumberOfSetBits(), all);

            s->setLiveMonitoring (false);
            expect (s->directlyHeardInputs().isZero());
        }

        beginTest ("controls that would end a take are refused while recording");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) });
            juce::String reason;
            s->onRecordingInterrupted = [&] (const juce::String& r) { reason = r; };

            s->toggleRecord();
            auto block = sine (2, 4800, 48000.0);
            player.process (block);

            s->setLiveMonitoring (true);
            s->setLooping (true);
            s->setPunch (true);
            s->setLoopRange ({ te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0) });
            s->renameTrack (0, "Renamed");
            for (int i = 0; i < 5; ++i) { player.process (block); juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }

            expect (s->isRecording(), "the take keeps going");
            expect (! s->liveMonitoring() && ! s->looping() && ! s->punch());
            expectWithinAbsoluteError (s->loopRange().getEnd().inSeconds(), 4.0, 1e-6);
            expectEquals (s->track (0)->getName(), juce::String ("Guitar"));
            expect (reason.isEmpty(), reason);

            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }

        beginTest ("recording isn't started with the disk nearly full");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->minimumFreeDiskBytes = std::numeric_limits<juce::int64>::max();
            expect (s->recordProblem().containsIgnoreCase ("space"), s->recordProblem());
            s->toggleRecord();
            expect (! s->isRecording());
        }

        beginTest ("count-in plus punch records only the punch range");
        {
            auto s = newSession();
            s->addTrack ("Vocal");
            s->setTrackInput (0, s->availableInputs()[1]);
            s->setArmed (0, true);
            s->setCountIn (te::Edit::CountIn::oneBar);
            s->setLoopRange ({ te::TimePosition::fromSeconds (3.0), te::TimePosition::fromSeconds (4.0) });
            s->setPunch (true);

            s->toggleRecord();
            for (int i = 0; i < 80; ++i) { auto block = sine (2, 4800, 48000.0); player.process (block); } // 2 s count-in + 6 s
            s->toggleRecord();
            for (int i = 0; i < 50 && s->isRecording(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);
            if (auto* c = clips.getFirst())
            {
                expectWithinAbsoluteError (c->getPosition().getStart().inSeconds(), 3.0, 0.02);
                expectWithinAbsoluteError (c->getPosition().getEnd().inSeconds(), 4.0, 0.02);
            }
            s->setPunch (false);
            s->setCountIn (te::Edit::CountIn::none);
        }

        beginTest ("lookahead effects are paused while recording and restored after");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            expect (s->lowLatencyMonitoring(), "on by default");

            auto* trackLimiter = s->addEffect (0, "limiter");
            auto* userBypassed = s->addEffect (0, "limiter");
            s->setEffectBypassed (*userBypassed, true);
            auto* eq = s->addEffect (0, "eq"); // no latency: untouched
            te::Plugin* masterLimiter = nullptr;
            for (auto* p : s->effectsOn (-1)) if (p->getLatencySeconds() > 0.0) masterLimiter = p;
            expect (masterLimiter != nullptr);

            s->addTrack ("Backing");
            auto* backingPitch = s->addEffect (1, "pitch");

            s->toggleRecord();
            player.process (4800);
            expect (s->isRecording());

            // Tracktion delays what you hear by the largest delay anywhere in the song, so all of it must go.
            for (auto* p : te::getAllPlugins (s->edit(), false))
                expect (p->getLatencySeconds() == 0.0, p->getName() + " still delays monitoring");

            expect (s->pausedEffectNames().contains (backingPitch->getName()), "effects on other tracks are paused too");
            expect (eq->getLatencySeconds() == 0.0 && ! s->isEffectBypassed (*eq), "effects without delay keep running");

            // Pausing is never part of the song: saving mid-take keeps every effect as the user set it.
            expect (trackLimiter->isEnabled() && ! s->isEffectBypassed (*trackLimiter) && ! s->isEffectBypassed (*masterLimiter));

            s->toggleRecord();
            for (int i = 0; i < 20 && s->isRecording(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

            expect (trackLimiter->getLatencySeconds() > 0.0 && masterLimiter->getLatencySeconds() > 0.0
                    && backingPitch->getLatencySeconds() > 0.0, "restored after recording");
            expect (s->pausedEffectNames().isEmpty());
            expect (s->isEffectBypassed (*userBypassed), "an effect the user had bypassed stays bypassed");
        }

        beginTest ("third-party plugins with a delay sit out the take too, even if the song is saved mid-take");
        {
            test::useFakePlugins();
            auto file = test::tempDir().getChildFile ("Rec.fakeplugin");
            file.replaceWithText ("effect Rec Lookahead 1024\neffect Rec Plain 0\n");
            auto& known = engine.getPluginManager().knownPluginList;
            juce::OwnedArray<juce::PluginDescription> found;
            test::FakePluginFormat format;
            known.scanAndAddFile (file.getFullPathName(), false, found, format);
            juce::PluginDescription lookahead, plain;
            for (auto& d : known.getTypes())
                if (d.fileOrIdentifier == file.getFullPathName())
                    (d.name == "Rec Lookahead" ? lookahead : plain) = d;

            ProjectFolder folder;
            {
                ProjectFolder::create (test::tempDir(), "Song", folder);
                auto s = Session::open (engine, folder);
                s->addTrack ("Guitar");
                s->setTrackInput (0, s->availableInputs()[0]);
                s->setArmed (0, true);
                auto* slow = s->addPlugin (0, lookahead);
                auto* fast = s->addPlugin (-1, plain);
                expect (slow != nullptr && fast != nullptr);
                s->edit().getTransport().ensureContextAllocated (true);
                expect (slow->getLatencySeconds() > 0.0);

                s->toggleRecord();
                player.process (4800);
                expect (s->isRecording());
                expect (s->pausedEffectNames().contains (slow->getName()));
                expect (! s->pausedEffectNames().contains (fast->getName()), "no delay: keeps running");
                expect (engine.getEngineBehaviour().shouldBypassedPluginsBeRemovedFromPlaybackGraph());
                expect (s->save(), "autosave mid-take");

                s->toggleRecord();
                for (int i = 0; i < 20 && s->isRecording(); ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

                expect (slow->isEnabled(), "back after the take");
                expect (! engine.getEngineBehaviour().shouldBypassedPluginsBeRemovedFromPlaybackGraph());
                expect (s->pausedEffectNames().isEmpty());
            }

            // A crash mid-take leaves the song as last saved: the plugin must come back enabled.
            {
                auto reopened = Session::open (engine, folder);
                auto fx = reopened->effectsOn (0);
                expectEquals (fx.size(), 1);
                expect (fx[0]->isEnabled());
                expect (! fx[0]->state.hasProperty ("tracksmithPausedForTake"));
            }
        }

        beginTest ("with low-latency monitoring off nothing is touched");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->setLowLatencyMonitoring (false);
            auto* lim = s->addEffect (0, "limiter");

            s->toggleRecord();
            player.process (4800);
            expect (lim->isEnabled() && lim->getLatencySeconds() > 0.0);
            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }

        beginTest ("recording stops with a reason when the interface stops");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            juce::String reason;
            s->onRecordingInterrupted = [&] (const juce::String& r) { reason = r; };

            s->toggleRecord();
            auto block = sine (2, 24000, 48000.0);
            player.process (block);

            auto& dm = engine.getDeviceManager().deviceManager;
            dm.closeAudioDevice();
            dm.restartLastAudioDevice();
            for (int i = 0; i < 20; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            expect (! s->isRecording());
            expect (reason.containsIgnoreCase ("interface"), reason);
            expectEquals (s->track (0)->getClips().size(), 1, "the take is kept");
        }

        beginTest ("recording stops with a reason when an armed input goes away");
        {
            auto s = newSession();
            s->addTrack ("Vocal");
            auto inputName = s->availableInputs()[1];
            s->setTrackInput (0, inputName);
            s->setArmed (0, true);
            juce::String reason;
            s->onRecordingInterrupted = [&] (const juce::String& r) { reason = r; };

            s->toggleRecord();
            auto block = sine (2, 24000, 48000.0);
            player.process (block);

            te::WaveInputDevice* device = nullptr;
            for (auto* d : engine.getDeviceManager().getWaveInputDevices())
                if (d->getName() == inputName)
                    device = d;

            expect (device != nullptr);
            if (device == nullptr)
                return;

            device->setEnabled (false);

            for (int i = 0; i < 20 && s->isRecording(); ++i)
            {
                player.process (block);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            }

            expect (! s->isRecording());
            expect (reason.contains (inputName), reason);
            expectEquals (s->track (0)->getClips().size(), 1, "the take so far is kept");

            for (auto* d : engine.getDeviceManager().getWaveInputDevices()) // the old object may be gone
                if (d->getName() == inputName)
                    d->setEnabled (true);

            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }

        beginTest ("recording stops with a reason when the disk is nearly full");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            juce::String reason;
            s->onRecordingInterrupted = [&] (const juce::String& r) { reason = r; };

            s->toggleRecord();
            s->minimumFreeDiskBytes = std::numeric_limits<juce::int64>::max(); // pretend the disk is full
            auto block = sine (2, 24000, 48000.0);

            for (int i = 0; i < 20 && s->isRecording(); ++i)
            {
                player.process (block);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            }

            expect (! s->isRecording());
            expect (reason.containsIgnoreCase ("space"), reason);
            expectEquals (s->track (0)->getClips().size(), 1, "the take so far is kept");
        }

        beginTest ("nothing can be edited while recording");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->addTrack ("Other");
            auto* clip = s->importAudio (1, test::writeSineWav (test::tempDir().getChildFile ("c.wav"), 2.0, 220.0, 48000.0), {});
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->toggleRecord();
            auto block = sine (2, 4800, 48000.0);
            player.process (block);

            expect (! s->moveClip (*clip, te::TimePosition::fromSeconds (1.0), 1));
            expect (! s->trimClipStart (*clip, te::TimePosition::fromSeconds (0.5)));
            expect (! s->trimClipEnd (*clip, te::TimePosition::fromSeconds (1.0)));
            expect (s->splitClip (*clip, te::TimePosition::fromSeconds (1.0)) == nullptr);
            expect (s->duplicateClip (*clip) == nullptr);
            expect (! s->setClipGainDb (*clip, -6.0f));
            expect (! s->setClipFades (*clip, te::TimeDuration::fromSeconds (0.1), {}));
            expect (! s->deleteClip (clip));
            expectWithinAbsoluteError (clip->getPosition().getStart().inSeconds(), 0.0, 1e-6);

            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }

        beginTest ("loop recording keeps every pass");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) });
            s->setLooping (true);
            expect (s->looping());
            expect (s->recordProblem().isNotEmpty(), "a 1 s loop is too short to record in");
            s->toggleRecord();
            expect (! s->isRecording());

            s->setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (2.5) });
            expect (s->recordProblem().isEmpty());
            s->toggleRecord();
            expect (s->isRecording());
            for (int i = 0; i < 60; ++i)            // 6 s: two full passes and part of a third
            {
                auto block = sine (2, 4800, 48000.0);
                player.process (block);
            }
            s->toggleRecord();
            for (int i = 0; i < 50 && s->isRecording(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

            auto clips = s->track (0)->getClips();
            expect (clips.size() >= 1);
            int takes = 0;
            for (auto* c : clips)
                takes += juce::jmax (1, s->numTakes (*c));
            logMessage ("clips " + juce::String (clips.size()) + ", takes " + juce::String (takes));
            expect (takes >= 2, "each loop pass is kept");

            double recordedSeconds = 0.0;
            for (auto& f : s->folder().audioDir().findChildFiles (juce::File::findFiles, true, "*.wav"))
                recordedSeconds += test::readInfo (f).seconds;
            expect (recordedSeconds >= 5.0, "no audio thrown away: " + juce::String (recordedSeconds));

            if (auto* c = clips.getFirst(); c != nullptr && s->numTakes (*c) > 1)
            {
                auto before = dynamic_cast<te::WaveAudioClip&> (*c).getOriginalFile();
                expect (s->setCurrentTake (*c, (s->currentTake (*c) + 1) % s->numTakes (*c)));
                expect (dynamic_cast<te::WaveAudioClip&> (*c).getOriginalFile() != before, "switching takes changes the audio");
                auto takesBefore = s->numTakes (*c);
                for (int i = 0; i < takesBefore; ++i)
                    s->setCurrentTake (*c, i);
                expectEquals (s->numTakes (*c), takesBefore, "switching never removes takes");
                expectEquals (s->currentTake (*c), takesBefore - 1);
                s->undo();
                expectEquals (s->currentTake (*c), takesBefore - 2);
            }

            s->setLooping (false);
        }

        beginTest ("punch records only inside the range");
        {
            auto s = newSession();
            s->addTrack ("Vocal");
            s->setTrackInput (0, s->availableInputs()[1]);
            s->setArmed (0, true);
            s->setLoopRange ({ te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) });
            s->setLooping (true);
            s->setPunch (true);
            expect (s->punch());
            expect (! s->looping(), "punch and loop recording are either-or");

            s->toggleRecord();
            for (int i = 0; i < 30; ++i)
            {
                auto block = sine (2, 4800, 48000.0);
                player.process (block);
            }
            s->toggleRecord();
            for (int i = 0; i < 50 && s->isRecording(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);
            if (auto* c = clips.getFirst())
            {
                expectWithinAbsoluteError (c->getPosition().getStart().inSeconds(), 1.0, 0.02);
                expectWithinAbsoluteError (c->getPosition().getEnd().inSeconds(), 2.0, 0.02);
            }
            s->setPunch (false);
        }

        beginTest ("playback pauses after the last recording ends");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("short.wav"), 0.5, 220.0, 48000.0), {});
            s->play();
            expect (s->isPlaying());

            for (int i = 0; i < 20 && s->isPlaying(); ++i)
            {
                player.process (4800); // 100 ms
                juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
            }

            expect (! s->isPlaying(), "should stop by itself after the end");
            expect (s->position().inSeconds() >= 0.5);
        }

        beginTest ("playing an empty song with the metronome keeps going");
        {
            auto s = newSession();
            s->setMetronome (true);
            s->play();

            for (int i = 0; i < 5; ++i)
            {
                player.process (4800);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
            }

            expect (s->isPlaying());
            s->stop();
        }

        beginTest ("new tracks pick the next free input");
        {
            auto s = newSession();
            auto inputs = s->availableInputs();
            s->addTrack ("One", true);
            s->addTrack ("Two", true);
            s->addTrack ("Three", true);
            s->addTrack ("No input", false);
            expectEquals (s->trackInput (0), inputs[0]);
            expectEquals (s->trackInput (1), inputs[1]);
            expectEquals (s->trackInput (2), inputs[0], "all inputs used: fall back to the first");
            expectEquals (s->trackInput (3), juce::String());
        }

        beginTest ("track names can't contain path separators");
        {
            auto s = newSession();
            auto* t = s->addTrack ("AC/DC: Vox\\Harm");
            expectEquals (t->getName(), juce::String ("AC-DC- Vox-Harm"));
            s->renameTrack (0, "Lead/Rhythm");
            expectEquals (s->track (0)->getName(), juce::String ("Lead-Rhythm"));
        }

        beginTest ("record does nothing with no armed track");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->toggleRecord();
            expect (! s->isRecording());
        }
    }
};

static RecordingTests recordingTests;
}
