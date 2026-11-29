#pragma once

#include "Theme.h"

namespace ts::stage
{
/** The deep indigo backdrop of the logo, with soft violet and pink glows. */
void paintBackdrop (juce::Graphics&, juce::Rectangle<int>);

/** A frosted panel: translucent fill, a faint top highlight and a hairline border. */
void paintGlass (juce::Graphics&, juce::Rectangle<float>, float radius);

/** The brand gradient, violet to pink, across an area. */
juce::ColourGradient brandGradient (juce::Rectangle<float>);

/** Icons in a 16 x 16 box, like the app's others. */
juce::Path icon (const juce::String& name);   // mic, note, link, wave, lyrics, sparkle, download, check, studio, play, pause, record, stop, export, external, plus
void drawIcon (juce::Graphics&, const juce::String& name, juce::Rectangle<float>, juce::Colour);

/** Buttons take a "style" (primary: the brand gradient; glass; danger) and an optional "icon". */
void style (juce::Button&, const juce::String& style, const juce::String& iconName = {});

/** The look of the karaoke and setup windows: pill buttons, glass menus, slim glowing sliders and
    switch toggles. */
class StageLook : public Theme
{
public:
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
};

/** A big round transport button: Play (white with the logo's indigo icon) or Record (red, with a
    pulsing ring while it records). */
class RoundButton : public juce::Button,
                    private juce::Timer
{
public:
    enum class Kind { play, record };
    explicit RoundButton (Kind);

    /** Playing (shows pause) or recording (shows stop and pulses). */
    void setActive (bool);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    void timerCallback() override { phase += 0.06f; repaint(); }
    Kind kind;
    bool active = false;
    float phase = 0.0f;
};
}
