#include "Theme.h"
#include "TracksmithAssets.h"

namespace ts
{
namespace fonts
{
    namespace
    {
        juce::Typeface::Ptr load (const void* data, size_t size)
        {
            return juce::Typeface::createSystemTypefaceFor (data, size);
        }

        juce::Typeface::Ptr interFor (Weight w)
        {
            static auto regular  = load (TracksmithAssets::InterRegular_ttf,  TracksmithAssets::InterRegular_ttfSize);
            static auto medium   = load (TracksmithAssets::InterMedium_ttf,   TracksmithAssets::InterMedium_ttfSize);
            static auto semibold = load (TracksmithAssets::InterSemiBold_ttf, TracksmithAssets::InterSemiBold_ttfSize);
            static auto bold     = load (TracksmithAssets::InterBold_ttf,     TracksmithAssets::InterBold_ttfSize);

            switch (w)
            {
                case Weight::medium:   return medium;
                case Weight::semibold: return semibold;
                case Weight::bold:     return bold;
                case Weight::regular:  break;
            }

            return regular;
        }

        juce::Typeface::Ptr monoFor (Weight w)
        {
            static auto medium   = load (TracksmithAssets::JetBrainsMonoMedium_ttf,   TracksmithAssets::JetBrainsMonoMedium_ttfSize);
            static auto semibold = load (TracksmithAssets::JetBrainsMonoSemiBold_ttf, TracksmithAssets::JetBrainsMonoSemiBold_ttfSize);
            return w == Weight::semibold || w == Weight::bold ? semibold : medium;
        }
    }

    juce::Font ui (float size, Weight w)    { return juce::Font (juce::FontOptions (interFor (w)).withHeight (size)); }
    juce::Font mono (float size, Weight w)  { return juce::Font (juce::FontOptions (monoFor (w)).withHeight (size)); }
    juce::Font caps (float size)            { return ui (size, Weight::semibold).withExtraKerningFactor (0.08f); }
}

juce::Image logoImage()
{
    static auto image = juce::ImageCache::getFromMemory (TracksmithAssets::logo256_png, TracksmithAssets::logo256_pngSize);
    return image;
}

//==============================================================================
Theme::Theme()
{
    using namespace colours;

    setColourScheme ({ base, panel, raised, line, text, accent, juce::Colours::black, accent, text });

    setColour (juce::ResizableWindow::backgroundColourId, base);
    setColour (juce::DocumentWindow::backgroundColourId, base);
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, raised);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, faint);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Label::textWhenEditingColourId, text);
    setColour (juce::Label::outlineWhenEditingColourId, accent);
    setColour (juce::TextEditor::backgroundColourId, well);
    setColour (juce::TextEditor::outlineColourId, line);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, raised.withAlpha (0.995f)); // non-opaque window, so corners can be rounded
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, line2);
    setColour (juce::TooltipWindow::backgroundColourId, raised2);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::ScrollBar::thumbColourId, line2);
    setColour (juce::Slider::thumbColourId, faderCap);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::backgroundColourId, well);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, line2);
    setColour (juce::ListBox::backgroundColourId, panel);
    setColour (juce::GroupComponent::outlineColourId, line);
    setColour (juce::GroupComponent::textColourId, dim);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ToggleButton::tickDisabledColourId, faint);
}

juce::Typeface::Ptr Theme::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return fonts::ui (f.getHeight(), f.isBold() ? fonts::Weight::semibold : fonts::Weight::regular).getTypefacePtr();

    return LookAndFeel_V4::getTypefaceForFont (f);
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto on = b.getToggleState();

    if (isChip (b))
    {
        g.setColour (down ? bg.brighter (0.2f) : over ? bg.brighter (0.1f) : bg);
        g.fillRoundedRectangle (r, 4.0f);
        return;
    }
    auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : bg;

    if (! b.isEnabled())   fill = fill.withMultipliedAlpha (0.5f);
    else if (down)         fill = fill.brighter (0.15f);
    else if (over)         fill = fill.brighter (0.06f);

    g.setColour (fill);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? fill : colours::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

juce::Font Theme::getTextButtonFont (juce::TextButton& b, int h)
{
    if (isChip (b))
        return fonts::mono (10.5f, fonts::Weight::semibold);

    return fonts::ui (juce::jmin (12.0f, h * 0.55f), fonts::Weight::semibold);
}

void Theme::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    auto c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    g.setColour (b.isEnabled() ? c : c.withMultipliedAlpha (0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void Theme::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    if (isChip (box))
    {
        // A compact chip with a routing arrow: the track's input.
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        auto over = box.isMouseOver (true);
        g.setColour (over ? colours::raised2 : colours::raised);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.getSelectedId() <= 1 ? colours::line2 : colours::line);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        if (box.getProperties()["chipIcon"].toString() == "grid")
        {
            // Four small squares: the snap grid.
            auto x = 8.0f, cy = h * 0.5f;
            g.setColour (box.getSelectedId() <= 1 ? colours::faint : colours::accent);
            for (int i = 0; i < 4; ++i)
                g.fillRect (x + (float) (i % 2) * 4.0f, cy - 4.0f + (float) (i / 2) * 4.0f, 3.0f, 3.0f);
            return;
        }

        juce::Path arrow;
        auto x = 8.0f, cy = h * 0.5f;
        arrow.startNewSubPath (x, cy - 4.0f);
        arrow.lineTo (x, cy + 1.0f);
        arrow.lineTo (x + 7.0f, cy + 1.0f);
        arrow.startNewSubPath (x + 4.5f, cy - 1.5f);
        arrow.lineTo (x + 7.0f, cy + 1.0f);
        arrow.lineTo (x + 4.5f, cy + 3.5f);
        g.setColour (colours::faint);
        g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (box.hasKeyboardFocus (true) ? colours::accent : colours::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    juce::Path arrow;
    auto cx = (float) w - 10.0f, cy = h * 0.5f;
    arrow.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
    g.setColour (colours::faint);
    g.fillPath (arrow);
}

bool Theme::isChip (const juce::Component& c)
{
    return c.getProperties()["chip"];
}

juce::Font Theme::getComboBoxFont (juce::ComboBox&)   { return fonts::ui (11.5f, fonts::Weight::medium); }
juce::Font Theme::getPopupMenuFont()                    { return fonts::ui (13.0f); }

void Theme::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    if (isChip (box))
    {
        label.setBounds (16, 0, box.getWidth() - 18, box.getHeight());
        label.setFont (fonts::ui (11.0f, fonts::Weight::medium));
        label.setColour (juce::Label::textColourId, box.getSelectedId() <= 1 ? colours::faint : colours::dim);
        return;
    }

    label.setBounds (2, 0, box.getWidth() - 18, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void Theme::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                              juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style == juce::Slider::LinearVertical)
    {
        // Fader: thin dark track and a flat cap with a centre line.
        auto cx = x + w * 0.5f;
        g.setColour (colours::well);
        g.fillRoundedRectangle (cx - 1.5f, (float) y, 3.0f, (float) h, 1.5f);

        juce::Rectangle<float> cap (cx - 13.0f, pos - 6.0f, 26.0f, 12.0f);
        g.setColour (colours::faderCap);
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (juce::Colour (0xff9a97a8));
        g.drawHorizontalLine ((int) cap.getBottom() - 1, cap.getX() + 2, cap.getRight() - 2);
        g.setColour (juce::Colour (0xff4a4758));
        g.drawHorizontalLine ((int) cap.getCentreY(), cap.getX() + 3, cap.getRight() - 3);
        return;
    }

    auto track = juce::Rectangle<float> ((float) x, y + h * 0.5f - 2.0f, (float) w, 4.0f);
    g.setColour (colours::raised2);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (s.findColour (juce::Slider::trackColourId));

    if (s.getProperties()["centred"])   // a value around 0: filled from the centre mark
    {
        auto mid = track.getCentreX();
        g.fillRoundedRectangle (track.withLeft (juce::jmin (mid, pos)).withRight (juce::jmax (mid, pos)), 2.0f);
        g.setColour (colours::faint);
        g.fillRect (mid - 0.5f, track.getY() - 3.0f, 1.0f, 10.0f);
    }
    else
    {
        g.fillRoundedRectangle (track.withRight (pos), 2.0f);
    }

    g.setColour (colours::faderCap);
    g.fillEllipse (pos - 5.0f, y + h * 0.5f - 5.0f, 10.0f, 10.0f);
}

void Theme::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.5f);
    auto size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);

    auto angle = start + pos * (end - start);
    auto c = r.getCentre();
    auto arcRadius = size * 0.5f - 1.5f;
    auto thickness = size >= 30.0f ? 2.5f : 2.0f;

    // Arc colour and whether the value grows from the centre (pan) come from the slider's properties.
    auto& props = slider.getProperties();
    auto arcColour = props.contains ("arcColour") ? juce::Colour ((juce::uint32) (juce::int64) props["arcColour"]) : colours::accent;
    auto from = (bool) props["bipolar"] ? (start + end) * 0.5f : start;

    juce::Path track, value;
    track.addCentredArc (c.x, c.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (colours::line2);
    g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (std::abs (angle - from) > 0.01f)
    {
        value.addCentredArc (c.x, c.y, arcRadius, arcRadius, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (slider.isEnabled() ? arcColour : colours::faint);
        g.strokePath (value, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    auto radius = arcRadius - thickness - 1.5f;
    g.setColour (colours::raised2);
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c));
    juce::Line<float> pointer (c.getPointOnCircumference (radius * 0.2f, angle), c.getPointOnCircumference (radius, angle));
    g.setColour (colours::text);
    g.drawLine (pointer, 1.6f);
}

void Theme::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    drawPopupMenuBackgroundWithOptions (g, w, h, {});
}

namespace
{
    constexpr int menuInset = 6;      // room for the shadow around the rounded panel
    constexpr float menuRadius = 8.0f;
}

void Theme::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&)
{
    g.fillAll (juce::Colours::transparentBlack);
    auto panel = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced ((float) menuInset - 2.0f);

    juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 10, { 0, 3 }).drawForPath (g, [&]
    {
        juce::Path p;
        p.addRoundedRectangle (panel, menuRadius);
        return p;
    }());

    g.setColour (colours::raised);
    g.fillRoundedRectangle (panel, menuRadius);
    g.setColour (colours::line2);
    g.drawRoundedRectangle (panel.reduced (0.5f), menuRadius, 1.0f);
}

int Theme::getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&)
{
    return menuInset + 4;
}

void Theme::preparePopupMenuWindow (juce::Component& window)
{
    window.setOpaque (false);
}

void Theme::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int,
                                                  int& idealWidth, int& idealHeight, const juce::PopupMenu::Options&)
{
    if (isSeparator)
    {
        idealWidth = 60;
        idealHeight = 9;
        return;
    }

    idealHeight = 28;
    idealWidth = juce::GlyphArrangement::getStringWidthInt (fonts::ui (12.5f, fonts::Weight::medium), text) + 110;
}

void Theme::getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int, int& idealWidth, int& idealHeight,
                                                           const juce::PopupMenu::Options&)
{
    idealHeight = 26;
    idealWidth = juce::GlyphArrangement::getStringWidthInt (fonts::caps(), text) + 40;
}

void Theme::drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                   const juce::String& name, const juce::PopupMenu::Options&)
{
    g.setColour (colours::faint);
    g.setFont (fonts::caps (9.5f));
    g.drawText (name.toUpperCase(), area.withTrimmedLeft (12).withTrimmedTop (6), juce::Justification::centredLeft);
}

void Theme::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted,
                                          const juce::PopupMenu::Item& item, const juce::PopupMenu::Options&)
{
    if (item.isSeparator)
    {
        g.setColour (colours::line);
        g.fillRect (area.withSizeKeepingCentre (area.getWidth() - 16, 1));
        return;
    }

    auto r = area.reduced (4, 1);
    auto active = item.isEnabled;
    auto destructive = item.text.startsWith ("Delete");

    if (highlighted && active)
    {
        g.setColour (colours::raised2);
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (destructive ? colours::record : colours::accent);
        g.fillRoundedRectangle (r.removeFromLeft (3).reduced (0, 5).toFloat(), 1.5f);
    }
    else
    {
        r.removeFromLeft (3);
    }

    auto content = r.reduced (8, 0);

    // Tick or colour swatch column
    auto lead = content.removeFromLeft (16);

    if (item.isTicked)
    {
        juce::Path tick;
        tick.startNewSubPath (0.0f, 4.5f);
        tick.lineTo (3.5f, 8.0f);
        tick.lineTo (10.0f, 1.0f);
        g.setColour (colours::accent);
        g.strokePath (tick, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation ((float) lead.getX(), (float) lead.getCentreY() - 4.5f));
    }
    else if (item.colour != juce::Colour() && item.colour.isOpaque())
    {
        g.setColour (item.colour);
        g.fillRoundedRectangle (lead.withSizeKeepingCentre (10, 10).toFloat(), 2.5f);
    }

    content.removeFromLeft (6);

    if (item.subMenu != nullptr)
    {
        auto arrowArea = content.removeFromRight (10).toFloat();
        juce::Path arrow;
        arrow.startNewSubPath (arrowArea.getCentreX() - 2.0f, arrowArea.getCentreY() - 4.0f);
        arrow.lineTo (arrowArea.getCentreX() + 2.0f, arrowArea.getCentreY());
        arrow.lineTo (arrowArea.getCentreX() - 2.0f, arrowArea.getCentreY() + 4.0f);
        g.setColour (colours::dim);
        g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (item.shortcutKeyDescription.isNotEmpty())
    {
        g.setFont (fonts::mono (11.0f, fonts::Weight::medium));
        g.setColour (colours::faint);
        g.drawText (item.shortcutKeyDescription, content, juce::Justification::centredRight);
    }

    auto textColour = ! active ? colours::faint : destructive ? colours::record : colours::text;
    g.setColour (textColour);
    g.setFont (fonts::ui (12.5f, fonts::Weight::medium));
    g.drawText (item.text, content, juce::Justification::centredLeft, true);
}

void Theme::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (colours::raised2);
    g.setColour (colours::line2);
    g.drawRect (0, 0, w, h);
    g.setColour (colours::text);
    g.setFont (fonts::ui (12.0f));
    g.drawFittedText (text, 8, 0, w - 16, h, juce::Justification::centredLeft, 3);
}

juce::Rectangle<int> Theme::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    auto width = juce::jmin (320, juce::GlyphArrangement::getStringWidthInt (fonts::ui (12.0f), text) + 18);
    return juce::Rectangle<int> (pos.x + 12, pos.y + 18, width, 26).constrainedWithin (parent);
}

void Theme::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                           int thumbStart, int thumbSize, bool over, bool down)
{
    auto thumb = vertical ? juce::Rectangle<int> (x + 3, thumbStart, w - 6, thumbSize)
                          : juce::Rectangle<int> (thumbStart, y + 3, thumbSize, h - 6);
    g.setColour (over || down ? colours::faint : colours::line2);
    g.fillRoundedRectangle (thumb.toFloat(), 3.0f);
}
}
