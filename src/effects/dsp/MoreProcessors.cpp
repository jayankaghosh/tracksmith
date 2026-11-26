// Sound processing for the milestone 3b effects.

#include "../Processors.h"
#include "Biquad.h"

namespace ts::effects
{
std::function<std::unique_ptr<Processor>()> makeMoreProcessor (const juce::String&)
{
    return {};
}
}
