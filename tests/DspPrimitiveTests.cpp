#include "TestHelpers.h"
#include "effects/dsp/Biquad.h"

namespace ts
{
struct DspPrimitiveTests : juce::UnitTest
{
    DspPrimitiveTests() : juce::UnitTest ("DspPrimitives", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("delay line reads stay inside the buffer at the wrap point");
        {
            dsp::DelayLine line;
            line.prepare (100);
            auto size = (int) line.buffer.size();

            // Fill so the write position sits just after the start, then read a delay that, in float
            // maths, used to land exactly one past the end of the buffer.
            for (int i = 0; i < size + 1; ++i)
                line.push ((float) i);

            for (auto d : { 0.0f, 0.00003f, 1.0f, 50.5f, (float) (size - 3), (float) (size - 3) + 0.99f })
            {
                auto v = line.read (d);
                expect (std::isfinite (v));
                expect (v >= 0.0f && v <= (float) size, juce::String (d) + " -> " + juce::String (v));
            }

            expectWithinAbsoluteError (line.read (0.0f), (float) size, 1e-4f);
            expectWithinAbsoluteError (line.read (1.0f), (float) size - 1.0f, 1e-4f);
            expectWithinAbsoluteError (line.read (0.5f), (float) size - 0.5f, 1e-4f);
        }
    }
};

static DspPrimitiveTests dspPrimitiveTests;
}
