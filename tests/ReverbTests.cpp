#include "EffectTestHelpers.h"

namespace ts
{
/** A reverb tail should be smooth noise, not a set of ringing tones (heard as a metallic, robotic voice). */
struct ReverbTests : juce::UnitTest
{
    ReverbTests() : juce::UnitTest ("Reverb", "Tracksmith") {}

    /** How far the strongest resonances stand above the typical level of the tail, in dB
        (99.5th percentile, 300 Hz to 6 kHz, averaged over four tail windows). */
    static float ringing (const juce::AudioBuffer<float>& b, double rate)
    {
        constexpr int order = 14, size = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> window (size, juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> sum (size / 2, 0.0f);

        for (int w = 0; w < 4; ++w)
        {
            std::vector<float> data (size * 2, 0.0f);
            auto start = (int) (0.25 * rate) + w * size / 2;

            for (int i = 0; i < size; ++i)
                data[(size_t) i] = b.getSample (0, start + i);

            window.multiplyWithWindowingTable (data.data(), size);
            fft.performFrequencyOnlyForwardTransform (data.data());

            for (int i = 0; i < size / 2; ++i)
                sum[(size_t) i] += data[(size_t) i] * data[(size_t) i];
        }

        // Each bin against the average of its neighbours (+-60 bins, about 175 Hz), so the tail's
        // overall tone does not count, only narrow peaks do.
        std::vector<float> ratio;
        for (int i = 0; i < size / 2; ++i)
            if (auto hz = i * rate / size; hz > 300.0 && hz < 6000.0)
            {
                double local = 0.0;
                for (int k = i - 60; k <= i + 60; ++k) local += sum[(size_t) k];
                ratio.push_back ((float) (sum[(size_t) i] / (local / 121.0)));
            }

        std::sort (ratio.begin(), ratio.end());
        return 10.0f * std::log10 (ratio[(size_t) (ratio.size() * 0.995)]);
    }

    void runTest() override
    {
        beginTest ("the vocal plate's tail does not ring");
        {
            constexpr double rate = 48000.0;
            test::EffectRig fx ("reverb", {}, rate);

            for (auto& [k, v] : std::vector<std::pair<juce::String, float>> { { "size", 60 }, { "decay", 2.2f }, { "damping", 30 }, { "predelay", 0 }, { "mix", 100 } })
                fx.set (k, v);

            juce::AudioBuffer<float> b (2, (int) (2.0 * rate));
            b.clear();
            b.setSample (0, 0, 1.0f);
            b.setSample (1, 0, 1.0f);
            fx.run (b);

            auto r = ringing (b, rate);
            logMessage ("ringing: " + juce::String (r, 2) + " dB");
            expectLessThan (r, ringingLimitDb);
        }

        beginTest ("the vocal plate sits behind the voice: a light mix, warm and short");
        {
            auto* info = effects::find ("reverb");
            const Preset* plate = nullptr;

            for (auto& pr : info->presets)
                if (pr.name == "Vocal Plate")
                    plate = &pr;

            expect (plate != nullptr);

            if (plate != nullptr)
            {
                auto value = [&] (const char* id) { for (auto& [k, v] : plate->values) if (k == id) return v; return -1.0f; };
                expectLessOrEqual (value ("mix"), 15.0f);
                expectLessOrEqual (value ("decay"), 1.8f);
                expectGreaterOrEqual (value ("damping"), 50.0f);
            }
        }
    }

    static constexpr float ringingLimitDb = 7.5f;
};

static ReverbTests reverbTests;
}
