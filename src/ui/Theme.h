#pragma once

#include <JuceHeader.h>

namespace ts
{
/** The Tracksmith palette: flat dark surfaces, one violet accent from the logo, and neon only
    where it carries meaning (playhead, record, meters). */
namespace colours
{
    inline const juce::Colour base     { 0xff0d0c12 };
    inline const juce::Colour panel    { 0xff13121a };
    inline const juce::Colour raised   { 0xff1a1823 };
    inline const juce::Colour raised2  { 0xff211f2c };
    inline const juce::Colour well     { 0xff0a090e };
    inline const juce::Colour line     { 0xff262335 };
    inline const juce::Colour line2    { 0xff322e45 };
    inline const juce::Colour gridFine { 0xff1a1824 };
    inline const juce::Colour text     { 0xffecebf2 };
    inline const juce::Colour dim      { 0xff8d8aa0 };
    inline const juce::Colour faint    { 0xff5b586c };
    inline const juce::Colour accent   { 0xff7c4dff };   // logo violet, lifted for dark backgrounds
    inline const juce::Colour indigo   { 0xff2b0679 };   // logo indigo
    inline const juce::Colour pink     { 0xffff4fa3 };   // playhead
    inline const juce::Colour record   { 0xffff3b5c };
    inline const juce::Colour solo     { 0xfff5c542 };
    inline const juce::Colour mute     { 0xff4aa3ff };
    inline const juce::Colour ok       { 0xff3ddc84 };
    inline const juce::Colour meterLo  { 0xff7c4dff };
    inline const juce::Colour meterMid { 0xffff4fa3 };
    inline const juce::Colour meterHi  { 0xffff9f43 };
    inline const juce::Colour faderCap { 0xffd9d7e3 };
    inline const juce::Colour teal     { 0xff3ddcc0 };   // reverb send
    inline const juce::Colour amber    { 0xffffb648 };   // delay send

    /** One colour per effect category, for the library dots. */
    inline juce::Colour categoryColour (int index)
    {
        static const juce::Colour palette[] = { juce::Colour (0xff3ddcc0), juce::Colour (0xff4aa3ff), juce::Colour (0xffffb648),
                                                juce::Colour (0xffc678dd), juce::Colour (0xffff7a59), juce::Colour (0xffa3e635) };
        return palette[(size_t) index % std::size (palette)];
    }

    // Legacy names used across the UI
    inline const juce::Colour background = base;
    inline const juce::Colour panelLight = raised;
    inline const juce::Colour outline    = line;
    inline const juce::Colour textDim    = dim;

    /** Track colours handed out in turn as tracks are added. */
    inline juce::Colour trackColour (int index)
    {
        static const juce::Colour palette[] = { juce::Colour (0xff8b6cff), juce::Colour (0xffff4fa3),
                                                juce::Colour (0xff3ddcc0), juce::Colour (0xffffb648),
                                                juce::Colour (0xff4aa3ff), juce::Colour (0xffc678dd),
                                                juce::Colour (0xffff7a59), juce::Colour (0xffa3e635) };
        return palette[(size_t) index % std::size (palette)];
    }
}

/** Inter for interface text, JetBrains Mono for numbers. Both are bundled (SIL Open Font License). */
namespace fonts
{
    enum class Weight { regular, medium, semibold, bold };

    juce::Font ui (float size, Weight = Weight::regular);
    juce::Font mono (float size, Weight = Weight::semibold);

    /** Small all-caps section label ("TRACKS", "TEMPO"). */
    juce::Font caps (float size = 9.5f);
}

/** The app logo (bundled). */
juce::Image logoImage();

/** App-wide look: flat controls with 1px borders and small radii. */
class Theme : public juce::LookAndFeel_V4
{
public:
    Theme();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    /** Components marked with the "chip" property draw as small chips (the track input). */
    static bool isChip (const juce::Component&);

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;

    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int w, int h, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>& area, bool highlighted,
                                       const juce::PopupMenu::Item&, const juce::PopupMenu::Options&) override;
    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics&, const juce::Rectangle<int>& area,
                                                const juce::String& name, const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight,
                                               int& idealWidth, int& idealHeight, const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int standardHeight,
                                                        int& idealWidth, int& idealHeight, const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override;
    void preparePopupMenuWindow (juce::Component&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override;
};
}
