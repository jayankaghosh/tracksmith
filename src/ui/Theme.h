#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace colours
{
    inline const juce::Colour background { 0xff16181d };
    inline const juce::Colour panel      { 0xff1f2229 };
    inline const juce::Colour panelLight { 0xff2a2e37 };
    inline const juce::Colour outline    { 0xff353a45 };
    inline const juce::Colour accent     { 0xffff7a3d };
    inline const juce::Colour record     { 0xffe5484d };
    inline const juce::Colour solo       { 0xfff5c542 };
    inline const juce::Colour mute       { 0xff4aa3ff };
    inline const juce::Colour text       { 0xffe6e6e6 };
    inline const juce::Colour textDim    { 0xff8b92a1 };

    /** Track colours handed out in turn as tracks are added. */
    inline juce::Colour trackColour (int index)
    {
        static const juce::Colour palette[] = { juce::Colour (0xffff7a3d), juce::Colour (0xff4aa3ff),
                                                juce::Colour (0xff3ddc97), juce::Colour (0xffc678dd),
                                                juce::Colour (0xfff5c542), juce::Colour (0xffff5f87),
                                                juce::Colour (0xff56d4e0), juce::Colour (0xffa3be8c) };
        return palette[(size_t) index % std::size (palette)];
    }
}

/** App-wide dark look. */
class Theme : public juce::LookAndFeel_V4
{
public:
    Theme();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOver, bool isButtonDown) override;
};
}
