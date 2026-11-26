#include "Processors.h"

namespace ts::effects
{
namespace
{
    struct PassThrough : Processor
    {
        void prepare (double, int, int) override {}
        void process (juce::AudioBuffer<float>&, int, int, const float*, const ProcessContext&) override {}
    };
}

std::function<std::unique_ptr<Processor>()> makeProcessor (const juce::String&)
{
    return [] { return std::make_unique<PassThrough>(); };
}
}
