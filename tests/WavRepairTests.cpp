#include "TestHelpers.h"
#include "core/WavRepair.h"

namespace ts
{
struct WavRepairTests : juce::UnitTest
{
    WavRepairTests() : juce::UnitTest ("WavRepair", "Tracksmith") {}

    /** Overwrites the RIFF size and the data chunk size with zero, as a crash mid-recording leaves them. */
    static void zeroSizes (const juce::File& f)
    {
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        auto* bytes = static_cast<char*> (data.getData());

        juce::ByteOrder::littleEndianInt (bytes + 4); // RIFF size at offset 4
        std::memset (bytes + 4, 0, 4);

        for (size_t pos = 12; pos + 8 <= data.getSize();)
        {
            auto size = juce::ByteOrder::littleEndianInt (bytes + pos + 4);

            if (std::memcmp (bytes + pos, "data", 4) == 0)
            {
                std::memset (bytes + pos + 4, 0, 4);
                break;
            }

            pos += 8 + size + (size & 1);
        }

        f.replaceWithData (data.getData(), data.getSize());
    }

    static juce::int64 lengthInSamples (const juce::File& f)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        return r != nullptr ? r->lengthInSamples : -1;
    }

    void runTest() override
    {
        beginTest ("intact file is ok");
        {
            auto f = test::writeSineWav (test::tempDir().getChildFile ("ok.wav"), 1.0, 440.0, 48000.0);
            juce::MemoryBlock before;
            f.loadFileAsData (before);
            expect (repairWavHeader (f) == WavRepairResult::ok);
            juce::MemoryBlock after;
            f.loadFileAsData (after);
            expect (before == after);
        }

        beginTest ("zeroed sizes are repaired");
        {
            auto f = test::writeSineWav (test::tempDir().getChildFile ("crash.wav"), 1.0, 440.0, 48000.0, 0.5f, 2);
            zeroSizes (f);
            expect (repairWavHeader (f) == WavRepairResult::repaired);
            expectEquals (lengthInSamples (f), (juce::int64) 48000);
        }

        beginTest ("truncated mid-frame");
        {
            auto f = test::writeSineWav (test::tempDir().getChildFile ("cut.wav"), 1.0, 440.0, 48000.0, 0.5f, 2);
            zeroSizes (f);
            test::truncateFile (f, f.getSize() - 2);
            expect (repairWavHeader (f) == WavRepairResult::repaired);
            expectEquals (lengthInSamples (f), (juce::int64) 47999);
        }

        beginTest ("non-wav");
        {
            auto f = test::tempDir().getChildFile ("notes.wav");
            f.replaceWithText ("not audio at all");
            expect (repairWavHeader (f) == WavRepairResult::notWav);
        }
    }
};

static WavRepairTests wavRepairTests;
}
