#pragma once

#include <JuceHeader.h>

namespace ts
{
enum class CpuArch { x86_64, arm64 };

/** The processor this app is running as. */
CpuArch thisMachine();

/** The architectures a Mach-O binary (thin or universal) contains; empty if it is not one. */
std::vector<CpuArch> architecturesOf (const juce::File& binary);

/** A plugin bundle's executable (Contents/MacOS/<name>, or the first file there). */
juce::File bundleExecutable (const juce::File& bundle);

/** False only when the plugin's binary is readable and has no slice for this machine (an Intel-only
    plugin on Apple Silicon). When it can't be told, it is left to the scanner. */
bool runsOnThisMac (const juce::File& bundleOrBinary);
}
