#include "TestHelpers.h"
#include "core/InputLevel.h"
#include "core/InputPeaks.h"

namespace ts
{
struct InputLevelTests : juce::UnitTest
{
    InputLevelTests() : juce::UnitTest ("InputLevel", "Tracksmith") {}

    /** One second of a quiet tone, with a too-loud burst (driven past full scale) at each of `bursts` seconds. */
    static juce::File takeWithBursts (std::initializer_list<double> bursts, float burstGain)
    {
        constexpr double rate = 44100.0;
        juce::AudioBuffer<float> b (1, (int) rate * 4);

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            auto t = i / rate;
            auto gain = 0.2f;

            for (auto at : bursts)
                if (t >= at && t < at + 0.05)
                    gain = burstGain;

            b.setSample (0, i, gain * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t));
        }

        auto f = test::tempDir().getChildFile ("take.wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        auto out = f.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (out.release(), rate, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    void runTest() override
    {
        beginTest ("a clean take has no clipped moments");
        expectEquals (countClippedMoments (takeWithBursts ({ 1.0, 2.0 }, 0.9f)), 0);

        beginTest ("each separate moment that hit the top counts once");
        expectEquals (countClippedMoments (takeWithBursts ({ 0.5, 1.5, 2.5 }, 3.0f)), 3);

        beginTest ("a missing file has none");
        expectEquals (countClippedMoments (juce::File ("/nowhere/take.wav")), 0);

        beginTest ("the warning names how often and what to do");
        {
            expect (clippingAdvice (0).isEmpty());
            auto advice = clippingAdvice (5);
            expect (advice.contains ("5 times"));
            expect (advice.contains ("Mic level"));
        }

        beginTest ("the raw input peak of each interface channel is kept until it's read");
        {
            juce::AudioDeviceManager dm;   // never opened: the callback is fed directly
            InputPeaks peaks (dm);
            juce::BigInteger active;
            active.setBit (0);
            active.setBit (3);             // device channels 0 and 3 arrive as inputs 0 and 1
            peaks.setActiveChannels (active);

            std::vector<float> a (256, 0.1f), b (256, 0.0f);
            b[100] = -1.0f;
            const float* ins[] = { a.data(), b.data() };
            peaks.audioDeviceIOCallbackWithContext (ins, 2, nullptr, 0, 256, {});
            a[5] = 0.5f;
            peaks.audioDeviceIOCallbackWithContext (ins, 2, nullptr, 0, 256, {});

            expectWithinAbsoluteError (peaks.takePeak (0), 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (peaks.takePeak (3), 1.0f, 1.0e-6f);
            expectEquals (peaks.takePeak (0), 0.0f, "reading starts it again");
            expectEquals (peaks.takePeak (1), 0.0f, "a channel that isn't active reads nothing");
            expectEquals (peaks.takePeak (-1), 0.0f);
        }

        beginTest ("the input light: green while singing, amber when loud, red when it clips");
        {
            expect (inputLightFor (0.0f) == InputLight::off);
            expect (inputLightFor (0.001f) == InputLight::off, "room noise");
            expect (inputLightFor (0.2f) == InputLight::good);
            expect (inputLightFor (0.6f) == InputLight::hot);
            expect (inputLightFor (0.999f) == InputLight::clipping);
        }

       #if JUCE_MAC
        beginTest ("the built-in mic's level can be read and set back unchanged");
        {
            // Reading the level doesn't open the microphone.
            if (auto level = deviceInputVolume ("MacBook Pro Microphone"))
            {
                logMessage ("built-in mic level " + juce::String (*level, 2));
                expect (*level >= 0.0f && *level <= 1.0f);
                expect (setDeviceInputVolume ("MacBook Pro Microphone", *level));
                expectWithinAbsoluteError (deviceInputVolume ("MacBook Pro Microphone").value_or (-1.0f), *level, 0.02f);
            }

            expect (! deviceInputVolume ("No Such Device 123").has_value());
            expect (! setDeviceInputVolume ("No Such Device 123", 0.5f));
        }
       #endif
    }
};

static InputLevelTests inputLevelTests;
}
