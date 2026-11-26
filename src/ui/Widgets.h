#pragma once

#include "Theme.h"
#include "core/MeterDisplay.h"

namespace ts
{
namespace te = tracktion;

/** Simple vector icons drawn in a 16x16 box. */
namespace icons
{
    juce::Path toStart();
    juce::Path stop();
    juce::Path play();
    juce::Path record();
    juce::Path gear();
    juce::Path plus();
    juce::Path cross();
    juce::Path headphones();
    juce::Path metronome();
    juce::Path loop();
    juce::Path tuningFork();
    juce::Path punch();
}

/** A square icon button. Styles: plain, primary (white with the logo's indigo icon), record. */
class IconButton : public juce::Button
{
public:
    enum class Style { plain, primary, record };

    IconButton (const juce::String& name, juce::Path icon, Style = Style::plain);

    void setIcon (juce::Path);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    juce::Path icon;
    Style style;
};

/** A pill toggle with an icon and a label, lit in the accent colour when on. */
class PillToggle : public juce::Button
{
public:
    PillToggle (const juce::String& text, juce::Path icon);
    void paintButton (juce::Graphics&, bool over, bool down) override;

    /** Optional second value after the label, in mono ("1 bar"). */
    void setDetail (const juce::String&);
    /** Where the detail text sits, so a click there can open its own menu. */
    juce::Rectangle<int> detailArea() const;
    /** Width that fits the icon, label and detail (just the icon when compact). */
    int idealWidth() const;

    /** Icon only, for narrow windows; the label moves into the tooltip's place. */
    void setCompact (bool);

    /** The modifier keys of the last click (on macOS a right-click is only visible here). */
    juce::ModifierKeys lastClickModifiers() const { return lastMods; }

protected:
    void clicked (const juce::ModifierKeys& mods) override { lastMods = mods; }

private:
    juce::Path icon;
    juce::String detail;
    bool compact = false;
    juce::ModifierKeys lastMods;
};

/** Small square text toggle used on tracks and strips (R, S, M). */
class Toggle : public juce::Button
{
public:
    Toggle (const juce::String& text, juce::Colour onColour, juce::Colour onText = juce::Colours::white);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    juce::Colour onColour, onText;
};

/** A segmented peak meter reading a Tracktion LevelMeasurer (keeps its plugin alive). */
class LevelMeter : public juce::Component,
                   private juce::Timer
{
public:
    enum class Orientation { horizontal, vertical };

    LevelMeter (Orientation, int numChannels);
    ~LevelMeter() override;

    /** Starts reading from a measurer owned by `owner` (a level meter plugin). Pass nullptr to detach. */
    void attach (te::LevelMeasurer*, te::Plugin::Ptr owner);

    /** Highest level shown in the last frame, in dB. */
    float getPeakDb() const { return juce::jmax (levels[0], levels[1]); }

    /** The held peak (1.5 s hold, then falling), across channels, in dB. */
    float getHeldPeakDb() const { return juce::jmax (holds[0].value(), holds[1].value()); }

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    Orientation orientation;
    int numChannels;
    te::LevelMeasurer* measurer = nullptr;
    te::Plugin::Ptr ownerPlugin;
    te::LevelMeasurer::Client client;
    float levels[2] { -100.0f, -100.0f };
    PeakHold holds[2];
};

/** Maps dB to a 0..1 meter position (with more room near the top, like a console meter). */
float meterProportion (float db);
}
