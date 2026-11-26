#include "TestHelpers.h"
#include "core/LatencyProbe.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
struct LatencyProbeTests : juce::UnitTest
{
    LatencyProbeTests() : juce::UnitTest ("LatencyProbe", "Tracksmith") {}

    static std::vector<float> delayed (const std::vector<float>& sent, int delay, int length, float noiseGain = 0.0f)
    {
        std::vector<float> out ((size_t) length, 0.0f);
        juce::Random rng (3);

        for (int i = 0; i < length; ++i)
        {
            auto src = i - delay;
            out[(size_t) i] = (src >= 0 && src < (int) sent.size() ? sent[(size_t) src] : 0.0f)
                              + noiseGain * (rng.nextFloat() * 2.0f - 1.0f);
        }

        return out;
    }

    void runTest() override
    {
        auto chirp = LatencyProbe::makeChirp();

        beginTest ("finds an exact delay");
        for (auto d : { 0, 37, 4800 })
        {
            auto rx = delayed (chirp, d, 8000);
            expectEquals (findImpulseDelay (chirp.data(), (int) chirp.size(), rx.data(), (int) rx.size()), d);
        }

        beginTest ("still finds it under noise");
        {
            auto rx = delayed (chirp, 512, 8000, 0.05f);
            expectWithinAbsoluteError (findImpulseDelay (chirp.data(), (int) chirp.size(), rx.data(), (int) rx.size()), 512, 1);
        }

        beginTest ("pure noise gives no answer");
        {
            std::vector<float> none (8000, 0.0f);
            auto rx = delayed (none, 0, 8000, 0.3f);
            expectEquals (findImpulseDelay (chirp.data(), (int) chirp.size(), rx.data(), (int) rx.size()), -1);
        }

        beginTest ("probe measures a loopback cable");
        {
            juce::AudioDeviceManager unusedManager;
            LatencyProbe probe (unusedManager, 0, 0, 48000.0);
            std::optional<int> result;
            bool done = false;
            probe.onResult = [&] (std::optional<int> r) { result = r; done = true; };
            probe.start();

            // A cable from output 1 to input 1 that delays by 1234 samples.
            constexpr int block = 256, cable = 1234;
            std::vector<float> line (cable + block * 2, 0.0f);
            juce::AudioBuffer<float> in (1, block), out (1, block);
            std::deque<float> wire (cable, 0.0f);

            for (int b = 0; b < 48000 * 3 / block && ! done; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    in.setSample (0, i, wire.front());
                    wire.pop_front();
                }

                probe.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 1, out.getArrayOfWritePointers(), 1, block, {});

                for (int i = 0; i < block; ++i)
                    wire.push_back (out.getSample (0, i));

                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }

            for (int i = 0; i < 50 && ! done; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

            expect (done);
            expect (result.has_value());
            if (result) expectWithinAbsoluteError (*result, cable, 1);
        }

        beginTest ("applying a measurement corrects only what the device didn't report");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (test::engine(), f);
            auto& dm = test::engine().getDeviceManager();
            auto reported = dm.getRecordAdjustmentSamples();
            auto rate = dm.deviceManager.getCurrentAudioDevice() != nullptr ? dm.deviceManager.getCurrentAudioDevice()->getCurrentSampleRate() : 48000.0;

            s->applyMeasuredLatency ("Test Interface", reported + 480);
            expectEquals (s->measuredLatency ("Test Interface").value_or (-1), reported + 480);

            for (auto* d : dm.getWaveInputDevices())
                expectWithinAbsoluteError (d->getRecordAdjustmentMs(), 480.0 * 1000.0 / rate, 0.01);

            s->applyMeasuredLatency ("Test Interface", reported); // no hidden latency: no extra correction
            for (auto* d : dm.getWaveInputDevices())
                expectWithinAbsoluteError (d->getRecordAdjustmentMs(), 0.0, 0.01);
        }

        beginTest ("a typed recording offset is applied and remembered");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (test::engine(), f);
            auto& dm = test::engine().getDeviceManager();

            s->setRecordingOffsetMs (12.5);
            expectWithinAbsoluteError (s->recordingOffsetMs(), 12.5, 1e-9);
            for (auto* d : dm.getWaveInputDevices())
                expectWithinAbsoluteError (d->getRecordAdjustmentMs(), 12.5, 0.01);

            s->setRecordingOffsetMs (900.0);
            expectWithinAbsoluteError (s->recordingOffsetMs(), 500.0, 1e-9, "clamped to what Tracktion allows");

            s->setRecordingOffsetMs (0.0);
            for (auto* d : dm.getWaveInputDevices())
                expectWithinAbsoluteError (d->getRecordAdjustmentMs(), 0.0, 0.01);
        }

        beginTest ("older takes can be shifted earlier in one step");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (test::engine(), f);
            s->addTrack ("Guitar");
            s->addTrack ("Vocal");
            auto* recorded = s->importAudio (1, test::writeSineWav (f.audioDir().getChildFile ("Vocal_Take_1.wav"), 1.0, 220.0, 48000.0),
                                             te::TimePosition::fromSeconds (2.0));
            auto* imported = s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("loop.wav"), 1.0, 220.0, 48000.0),
                                             te::TimePosition::fromSeconds (2.0));

            expectEquals (s->recordedTakeCount(), 1);
            expect (s->shiftRecordedTakes (te::TimeDuration::fromSeconds (-0.025)));
            expectWithinAbsoluteError (recorded->getPosition().getStart().inSeconds(), 1.975, 1e-6);
            expectWithinAbsoluteError (imported->getPosition().getStart().inSeconds(), 2.0, 1e-6);
            s->undo();
            expectWithinAbsoluteError (recorded->getPosition().getStart().inSeconds(), 2.0, 1e-6);
        }

        beginTest ("a take at bar 1 still moves earlier (by trimming its start)");
        {
            ProjectFolder f;
            ProjectFolder::create (test::tempDir(), "Song", f);
            auto s = Session::open (test::engine(), f);
            s->addTrack ("Vocal");
            auto* take = s->importAudio (0, test::writeSineWav (f.audioDir().getChildFile ("Vocal_Take_1.wav"), 1.0, 220.0, 48000.0), {});
            expect (s->shiftRecordedTakes (te::TimeDuration::fromSeconds (-0.025)));
            expectWithinAbsoluteError (take->getPosition().getStart().inSeconds(), 0.0, 1e-6);
            expectWithinAbsoluteError (take->getPosition().getOffset().inSeconds(), 0.025, 1e-6);
            expectWithinAbsoluteError (take->getPosition().getLength().inSeconds(), 0.975, 1e-6);
        }
    }
};

static LatencyProbeTests latencyProbeTests;
}
