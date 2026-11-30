#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"

namespace ts::mobile
{
/** The desktop's palette and fonts at phone sizes: thumb-sized controls, big type. */
class MobileLook : public Theme
{
public:
    MobileLook();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight,
                                               int& idealWidth, int& idealHeight, const juce::PopupMenu::Options&) override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
};

/** A button drawn as a filled pill (primary) or an outlined one. */
class PillButton : public juce::TextButton
{
public:
    explicit PillButton (const juce::String& text, bool primary = false);
    bool primary;
};

/** A round icon button: play, pause, record, back, share, mic... drawn as paths. */
class IconButton : public juce::Button
{
public:
    enum class Icon { play, pause, record, stop, back, share, mic, sliders, plus, close, search, trash, chevron };

    explicit IconButton (Icon, juce::Colour fill = colours::raised2, juce::Colour ink = colours::text);
    void setIcon (Icon i)       { icon = i; repaint(); }
    void setColours (juce::Colour f, juce::Colour i) { fill = f; ink = i; repaint(); }
    void paintButton (juce::Graphics&, bool over, bool down) override;

    static juce::Path pathFor (Icon, juce::Rectangle<float>);

private:
    Icon icon;
    juce::Colour fill, ink;
};

/** A labelled slider row: "Music   ────●──── -3 dB". */
class LevelRow : public juce::Component
{
public:
    LevelRow (const juce::String& label, double min, double max, double value, const juce::String& unit = " dB");
    std::function<void (double)> onChange;
    juce::Slider slider;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::String label, unit;
};

/** Progress as a ring with the percentage inside. */
class ProgressRing : public juce::Component
{
public:
    void setProgress (float p) { progress = p; repaint(); }
    void paint (juce::Graphics&) override;

private:
    float progress = 0.0f;
};

/** A mic level bar that falls back smoothly. */
class LevelMeter : public juce::Component
{
public:
    void push (float peak);
    void paint (juce::Graphics&) override;

private:
    float level = 0.0f;
};

/** A panel that slides up from the bottom with a title and a close button; its content scrolls. */
class Sheet : public juce::Component
{
public:
    Sheet (const juce::String& title, std::unique_ptr<juce::Component> content);
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;    // a tap above the panel closes it
    juce::Component* content() const { return body.get(); }
    /** The panel's height as a share of the screen. */
    float share = 0.78f;

private:
    juce::Rectangle<int> panelBounds() const;
    juce::String title;
    std::unique_ptr<juce::Component> body;
    juce::Viewport viewport;
    IconButton close { IconButton::Icon::close };
};

/** Content for a Sheet: a column of rows, each with its own height. */
class Column : public juce::Component
{
public:
    void add (juce::Component& c, int height)                         { addAndMakeVisible (c); rows.push_back ({ &c, height }); }
    void addOwned (std::unique_ptr<juce::Component> c, int height)    { add (*c, height); owned.push_back (std::move (c)); }
    void addHeading (const juce::String& text);
    void clear()                                                       { removeAllChildren(); rows.clear(); owned.clear(); }
    /** Lays the rows out at this width and sets the height to fit. */
    void layout (int width);
    void resized() override;

private:
    struct Row { juce::Component* c; int height; };
    std::vector<Row> rows;
    std::vector<std::unique_ptr<juce::Component>> owned;
};

/** A short message at the bottom of the screen that fades after a few seconds. */
class Toast : public juce::Component, private juce::Timer
{
public:
    void show (const juce::String& text);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    juce::String text;
};

/** "3:07" */
juce::String formatTime (double seconds);
/** The safe area of the screen (inside the status bar, notch and gesture bar). */
juce::BorderSize<int> safeInsets();
}
