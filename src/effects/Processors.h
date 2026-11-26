#pragma once

#include "Processor.h"

namespace ts::effects
{
/** Returns a factory for the processor behind an effect id (a pass-through for unknown ids). */
std::function<std::unique_ptr<Processor>()> makeProcessor (const juce::String& effectId);
}
