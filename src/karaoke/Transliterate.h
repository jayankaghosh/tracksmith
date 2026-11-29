#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Bengali and Hindi (Devanagari) lyrics in English letters, spelled the way people type them
    ("সে চক্রব্যূহে আজও" -> "Se chokrobyuhe ajo"). Other text is left alone. */
juce::String inEnglishLetters (const juce::String& line);

/** True when the text has Bengali or Devanagari letters in it. */
bool hasIndicLetters (const juce::String&);
}
