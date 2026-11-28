#include "InputLevel.h"

#if JUCE_MAC
namespace ts::coreaudio
{
std::optional<float> inputVolume (const std::string& deviceName);
bool setInputVolume (const std::string& deviceName, float level);
}
#endif

namespace ts
{
std::optional<float> deviceInputVolume (const juce::String& deviceName)
{
   #if JUCE_MAC
    return coreaudio::inputVolume (deviceName.toStdString());
   #else
    juce::ignoreUnused (deviceName);
    return std::nullopt;
   #endif
}

bool setDeviceInputVolume (const juce::String& deviceName, float level)
{
   #if JUCE_MAC
    return coreaudio::setInputVolume (deviceName.toStdString(), level);
   #else
    juce::ignoreUnused (deviceName, level);
    return false;
   #endif
}

int countClippedMoments (const juce::File& take)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (take));

    if (reader == nullptr)
        return 0;

    // Two full-scale samples in a row is clipping; a single one can be a clean peak.
    constexpr float top = 0.999f;
    const auto gap = (juce::int64) (reader->sampleRate * 0.1);
    const int numChannels = (int) reader->numChannels;
    juce::AudioBuffer<float> block (numChannels, 65536);

    int moments = 0;
    juce::int64 lastClip = std::numeric_limits<juce::int64>::min() / 2;
    std::vector<bool> previousWasTop ((size_t) numChannels, false);

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block.getNumSamples())
    {
        auto n = (int) std::min<juce::int64> (block.getNumSamples(), reader->lengthInSamples - pos);
        reader->read (&block, 0, n, pos, true, true);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = block.getReadPointer (ch);

            for (int i = 0; i < n; ++i)
            {
                bool atTop = std::abs (data[i]) >= top;

                if (atTop && previousWasTop[(size_t) ch])
                {
                    if (pos + i - lastClip > gap)
                        ++moments;

                    lastClip = pos + i;
                }

                previousWasTop[(size_t) ch] = atTop;
            }
        }
    }

    return moments;
}

juce::String clippingAdvice (int clippedMoments)
{
    if (clippedMoments <= 0)
        return {};

    return "Your mic was too loud in that take: it hit the top " + juce::String (clippedMoments)
         + (clippedMoments == 1 ? " time" : " times")
         + ", which sounds like crackling. Turn the Mic level down in Audio Settings (or the gain knob "
           "on your interface), or sing a little further from the mic, then record again.";
}
}
