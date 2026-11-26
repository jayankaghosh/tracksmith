#include "TestHelpers.h"
#include "drums/DrumKit.h"

namespace ts
{
struct DrumKitTests : juce::UnitTest
{
    DrumKitTests() : juce::UnitTest ("DrumKit", "Tracksmith") {}

    /** Share of the energy below (or above) a frequency, using a steep filter. */
    static double shareBelow (const juce::AudioBuffer<float>& b, double rate, double hz, bool below)
    {
        juce::AudioBuffer<float> f;
        f.makeCopyOf (b);
        for (int pass = 0; pass < 4; ++pass)
        {
            juce::IIRFilter filter;
            filter.setCoefficients (below ? juce::IIRCoefficients::makeLowPass (rate, hz) : juce::IIRCoefficients::makeHighPass (rate, hz));
            filter.processSamples (f.getWritePointer (0), f.getNumSamples());
        }

        auto energy = [] (const juce::AudioBuffer<float>& x) { double e = 0; for (int i = 0; i < x.getNumSamples(); ++i) e += x.getSample (0, i) * x.getSample (0, i); return e; };
        return energy (f) / juce::jmax (1.0e-12, energy (b));
    }

    void runTest() override
    {
        constexpr double rate = 48000.0;

        beginTest ("three built-in kits with names");
        {
            auto kits = builtInKits();
            expectEquals ((int) kits.size(), 3);
            expect (kits[0].first == "classic");
            for (auto& [id, name] : kits)
                expect (name.isNotEmpty());
        }

        beginTest ("every sound of every kit is audible, below full scale and ends in silence");
        for (auto& [id, name] : builtInKits())
        {
            auto kit = buildKit (id, rate);
            expect (kit != nullptr, id);
            if (kit == nullptr) continue;

            expectEquals (kit->sampleRate, rate);

            for (int v = 0; v < numDrumVoices; ++v)
            {
                auto& s = kit->sounds[(size_t) v];
                auto label = id + " " + drumVoiceName ((DrumVoice) v);
                expect (s.getNumSamples() > (int) (0.03 * rate), label + " long enough");
                auto peak = s.getMagnitude (0, s.getNumSamples());
                expect (peak > 0.1f && peak <= 1.0f, label + " peak " + juce::String (peak));
                auto tail = s.getRMSLevel (0, s.getNumSamples() - (int) (0.002 * rate), (int) (0.002 * rate));
                expectLessThan (juce::Decibels::gainToDecibels (tail, -200.0f), -40.0f, label + " ends quietly");
                expect (std::abs (kit->pan[(size_t) v]) <= 1.0f);
            }
        }

        beginTest ("kicks are low and hats are high");
        for (auto& [id, name] : builtInKits())
        {
            auto kit = buildKit (id, rate);
            expectGreaterThan (shareBelow (kit->sounds[(size_t) DrumVoice::kick], rate, 200.0, true), 0.6, id + " kick");
            expectGreaterThan (shareBelow (kit->sounds[(size_t) DrumVoice::closedHat], rate, 4000.0, false), 0.6, id + " hat");
            expectGreaterThan (shareBelow (kit->sounds[(size_t) DrumVoice::crash], rate, 3000.0, false), 0.5, id + " crash");
        }

        beginTest ("kits are built for the sample rate they will play at");
        {
            auto a = buildKit ("classic", 44100.0), b = buildKit ("classic", 96000.0);
            auto ratio = (double) b->sounds[0].getNumSamples() / a->sounds[0].getNumSamples();
            expectWithinAbsoluteError (ratio, 96000.0 / 44100.0, 0.01);
        }

        beginTest ("a folder of WAV files becomes a kit, matched by name, missing sounds from the classic kit");
        {
            auto dir = test::tempDir().getChildFile ("MyKit");
            dir.createDirectory();
            test::writeSineWav (dir.getChildFile ("BD Kick 01.wav"), 0.5, 55.0, 44100.0, 0.8f);
            test::writeSineWav (dir.getChildFile ("Snare Tight.wav"), 0.3, 400.0, 48000.0, 0.7f);
            test::writeSineWav (dir.getChildFile ("Hihat Closed.wav"), 0.1, 9000.0, 48000.0, 0.5f);
            test::writeSineWav (dir.getChildFile ("Open Hat.wav"), 0.4, 8000.0, 48000.0, 0.5f);
            test::writeSineWav (dir.getChildFile ("Floor Tom.wav"), 0.4, 90.0, 48000.0, 0.5f);
            dir.getChildFile ("notes.txt").replaceWithText ("not audio");

            auto kit = buildKit ("folder:" + dir.getFullPathName(), rate);
            expect (kit != nullptr);
            if (kit == nullptr) return;

            auto classic = buildKit ("classic", rate);
            // The kick came from a 44.1 kHz file: resampled to 48 kHz.
            expectWithinAbsoluteError (kit->sounds[(size_t) DrumVoice::kick].getNumSamples(), (int) (0.5 * rate), 4);
            expectWithinAbsoluteError (kit->sounds[(size_t) DrumVoice::snare].getMagnitude (0, kit->sounds[1].getNumSamples()), 0.7f, 0.02f);
            expectEquals (kit->sounds[(size_t) DrumVoice::openHat].getNumSamples(), (int) (0.4 * rate));
            expectEquals (kit->sounds[(size_t) DrumVoice::closedHat].getNumSamples(), (int) (0.1 * rate));
            expectEquals (kit->sounds[(size_t) DrumVoice::lowTom].getNumSamples(), (int) (0.4 * rate));
            expectEquals (kit->sounds[(size_t) DrumVoice::ride].getNumSamples(), classic->sounds[(size_t) DrumVoice::ride].getNumSamples());
            expectEquals (kitDisplayName ("folder:" + dir.getFullPathName()), juce::String ("MyKit"));
        }

        beginTest ("a folder that has gone missing still gives a working kit");
        {
            auto kit = buildKit ("folder:/no/such/folder", rate);
            expect (kit != nullptr);
            expect (kit->sounds[0].getNumSamples() > 0);
            auto unknown = buildKit ("nonsense", rate);
            expect (unknown != nullptr && unknown->sounds[0].getNumSamples() > 0);
        }
    }
};

static DrumKitTests drumKitTests;
}
