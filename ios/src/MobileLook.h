#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"   // the Tracksmith palette (colours::), shared with the desktop

namespace ts::ios
{
/** Inter, as on the desktop, at phone sizes. */
namespace type
{
    enum class Weight { regular, medium, semibold, bold };
    juce::Font ui (float size, Weight = Weight::regular);
    juce::Font mono (float size);
}

/** Touch sizes: nothing tappable is smaller than Apple's 44 point minimum. */
namespace touch
{
    constexpr int minimum = 44;
    constexpr int row = 56;
    constexpr int gutter = 16;
}

/** Big rounded buttons, thick sliders with a fat thumb, pill toggles: made for thumbs, not a mouse. */
class MobileLook : public juce::LookAndFeel_V4
{
public:
    MobileLook();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override {}
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool isSeparator, int standardHeight, int& w, int& h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcut,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;

    /** Buttons with this property set to "primary" are filled with the accent; "danger" with record red. */
    static void setKind (juce::Component&, const juce::String& kind);
};

/** A ring that fills as a long job runs (the vocal remover, the lyrics listener), with the percentage inside. */
class ProgressRing : public juce::Component
{
public:
    void setProgress (double p) { if (std::abs (p - progress) > 0.001) { progress = p; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    double progress = 0.0;
};

/** The round play and record buttons of the transport. */
class RoundButton : public juce::Button
{
public:
    enum class Kind { play, record };
    explicit RoundButton (Kind k) : juce::Button ({}), kind (k) {}

    void setActive (bool a) { if (a != active) { active = a; repaint(); } }
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    Kind kind;
    bool active = false;   // playing, or recording
};

/** A vertical level meter, drawn from a 0..1 peak. */
void drawMeter (juce::Graphics&, juce::Rectangle<float>, float peak);

/** Seconds as "3:07". */
juce::String clockText (double seconds);
}
