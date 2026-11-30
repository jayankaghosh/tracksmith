#include "MobileLook.h"
#include "TracksmithAssets.h"

namespace ts::ios
{
namespace type
{
    namespace
    {
        juce::Typeface::Ptr inter (Weight w)
        {
            static auto regular  = juce::Typeface::createSystemTypefaceFor (TracksmithAssets::InterRegular_ttf,  TracksmithAssets::InterRegular_ttfSize);
            static auto medium   = juce::Typeface::createSystemTypefaceFor (TracksmithAssets::InterMedium_ttf,   TracksmithAssets::InterMedium_ttfSize);
            static auto semibold = juce::Typeface::createSystemTypefaceFor (TracksmithAssets::InterSemiBold_ttf, TracksmithAssets::InterSemiBold_ttfSize);
            static auto bold     = juce::Typeface::createSystemTypefaceFor (TracksmithAssets::InterBold_ttf,     TracksmithAssets::InterBold_ttfSize);

            switch (w)
            {
                case Weight::medium:   return medium;
                case Weight::semibold: return semibold;
                case Weight::bold:     return bold;
                case Weight::regular:  break;
            }

            return regular;
        }
    }

    juce::Font ui (float size, Weight w)
    {
        return juce::Font (juce::FontOptions (inter (w)).withHeight (size));
    }

    juce::Font mono (float size)
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (TracksmithAssets::JetBrainsMonoSemiBold_ttf, TracksmithAssets::JetBrainsMonoSemiBold_ttfSize);
        return juce::Font (juce::FontOptions (t).withHeight (size));
    }
}

MobileLook::MobileLook()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::base);
    setColour (juce::TextButton::buttonColourId, colours::raised2);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, colours::text);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::TextEditor::textColourId, colours::text);
    setColour (juce::TextEditor::backgroundColourId, colours::raised);
    setColour (juce::TextEditor::highlightColourId, colours::accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, colours::raised);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.3f));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::text);
    setColour (juce::ScrollBar::thumbColourId, colours::line2);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::trackColourId, colours::accent);
}

juce::Typeface::Ptr MobileLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return type::ui (f.getHeight(), f.isBold() ? type::Weight::semibold : type::Weight::regular).getTypefacePtr();

    return LookAndFeel_V4::getTypefaceForFont (f);
}

void MobileLook::setKind (juce::Component& c, const juce::String& kind)
{
    c.getProperties().set ("kind", kind);
    c.repaint();
}

void MobileLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto kind = b.getProperties()["kind"].toString();
    auto radius = juce::jmin (14.0f, r.getHeight() / 2.0f);
    auto fill = kind == "primary" ? colours::accent : kind == "danger" ? colours::record
              : kind == "ghost" ? juce::Colours::transparentBlack : colours::raised2;

    if (b.getToggleState() && kind.isEmpty())
        fill = colours::accent.withAlpha (0.35f);

    if (! b.isEnabled())
        fill = fill.withMultipliedAlpha (0.4f);

    g.setColour (down ? fill.brighter (0.15f) : fill);
    g.fillRoundedRectangle (r, radius);

    if (kind == "ghost" || b.getToggleState())
    {
        g.setColour (b.getToggleState() ? colours::accent : colours::line2);
        g.drawRoundedRectangle (r, radius, 1.0f);
    }
}

juce::Font MobileLook::getTextButtonFont (juce::TextButton&, int h)
{
    return type::ui (juce::jlimit (13.0f, 17.0f, h * 0.36f), type::Weight::semibold);
}

void MobileLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (colours::text.withAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (10, 0), juce::Justification::centred, 2);
}

void MobileLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    // An iOS-style switch on the right, the label on the left.
    auto r = b.getLocalBounds();
    auto sw = r.removeFromRight (52).withSizeKeepingCentre (50, 30).toFloat();
    auto on = b.getToggleState();
    g.setColour (on ? colours::accent : colours::line2);
    g.fillRoundedRectangle (sw, 15.0f);
    g.setColour (juce::Colours::white.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.fillEllipse (juce::Rectangle<float> (26.0f, 26.0f).withCentre ({ on ? sw.getRight() - 15.0f : sw.getX() + 15.0f, sw.getCentreY() }));
    g.setColour (colours::text.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (type::ui (16.0f, type::Weight::medium));
    g.drawFittedText (b.getButtonText(), r.withTrimmedRight (8), juce::Justification::centredLeft, 2);
}

void MobileLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                   juce::Slider::SliderStyle, juce::Slider& s)
{
    auto track = juce::Rectangle<float> ((float) x, (float) y + h / 2.0f - 3.0f, (float) w, 6.0f);
    auto accent = s.findColour (juce::Slider::trackColourId);
    g.setColour (colours::line2);
    g.fillRoundedRectangle (track, 3.0f);
    g.setColour (accent.withAlpha (s.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (track.withRight (pos), 3.0f);
    g.setColour (juce::Colours::white.withAlpha (s.isEnabled() ? 1.0f : 0.5f));
    g.fillEllipse (juce::Rectangle<float> (24.0f, 24.0f).withCentre ({ pos, track.getCentreY() }));
}

juce::Font MobileLook::getLabelFont (juce::Label& l)
{
    return type::ui (l.getFont().getHeight() > 0.0f ? l.getFont().getHeight() : 15.0f);
}

void MobileLook::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (colours::raised);
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h), 10.0f);
}

juce::Font MobileLook::getPopupMenuFont() { return type::ui (17.0f); }

void MobileLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colours::raised);
    g.setColour (colours::line2);
    g.drawRect (0, 0, w, h);
}

void MobileLook::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& w, int& h)
{
    h = isSeparator ? 9 : touch::minimum + 4;
    w = juce::GlyphArrangement::getStringWidthInt (getPopupMenuFont(), text) + 60;
}

void MobileLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                    bool isTicked, bool, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (colours::line2);
        g.fillRect (area.withSizeKeepingCentre (area.getWidth() - 24, 1));
        return;
    }

    if (isHighlighted && isActive)
    {
        g.setColour (colours::accent.withAlpha (0.3f));
        g.fillRect (area);
    }

    auto r = area.reduced (18, 0);
    g.setColour (colours::text.withAlpha (isActive ? 1.0f : 0.4f));
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, r, juce::Justification::centredLeft, 1);

    if (isTicked)
    {
        g.setColour (colours::accent);
        g.fillEllipse (r.removeFromRight (10).withSizeKeepingCentre (10, 10).toFloat());
    }
}

//==============================================================================
void ProgressRing::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (8.0f);
    auto size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    auto thickness = size * 0.07f;

    juce::Path back;
    back.addCentredArc (r.getCentreX(), r.getCentreY(), size / 2 - thickness, size / 2 - thickness, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
    g.setColour (colours::line);
    g.strokePath (back, juce::PathStrokeType (thickness));

    juce::Path arc;
    arc.addCentredArc (r.getCentreX(), r.getCentreY(), size / 2 - thickness, size / 2 - thickness, 0.0f, 0.0f,
                       juce::MathConstants<float>::twoPi * (float) juce::jlimit (0.0, 1.0, progress), true);
    g.setGradientFill (juce::ColourGradient (colours::pink, r.getX(), r.getY(), colours::accent, r.getRight(), r.getBottom(), false));
    g.strokePath (arc, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (colours::text);
    g.setFont (type::ui (size * 0.22f, type::Weight::bold));
    g.drawText (juce::String (juce::roundToInt (progress * 100.0)) + "%", r, juce::Justification::centred);
}

//==============================================================================
void RoundButton::paintButton (juce::Graphics& g, bool, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    auto size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    auto alpha = isEnabled() ? 1.0f : 0.35f;

    if (kind == Kind::record)
    {
        r = r.reduced (size * 0.08f);   // room for the glow while recording
        size = r.getWidth();
        g.setColour (colours::record.withAlpha (alpha * (down ? 0.8f : 1.0f)));
        g.fillEllipse (r);

        if (active)
        {
            juce::DropShadow (colours::record.withAlpha (0.7f), 24, {}).drawForRectangle (g, r.toNearestInt());
            g.setColour (juce::Colours::white);
            g.fillRoundedRectangle (r.withSizeKeepingCentre (size * 0.32f, size * 0.32f), 4.0f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.fillEllipse (r.withSizeKeepingCentre (size * 0.34f, size * 0.34f));
        }
        return;
    }

    g.setColour (colours::raised2.withAlpha (alpha));
    g.fillEllipse (r);
    g.setColour (colours::line2);
    g.drawEllipse (r, 1.0f);
    g.setColour (colours::text.withAlpha (alpha));
    auto c = r.getCentre();
    auto s = size * 0.18f;

    if (active)
    {
        g.fillRoundedRectangle (juce::Rectangle<float> (s * 0.7f, s * 2.0f).withCentre (c.translated (-s * 0.55f, 0.0f)), 2.0f);
        g.fillRoundedRectangle (juce::Rectangle<float> (s * 0.7f, s * 2.0f).withCentre (c.translated (s * 0.55f, 0.0f)), 2.0f);
    }
    else
    {
        juce::Path tri;
        tri.addTriangle (c.x - s * 0.7f, c.y - s, c.x - s * 0.7f, c.y + s, c.x + s, c.y);
        g.fillPath (tri);
    }
}

void drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float peak)
{
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    auto db = juce::Decibels::gainToDecibels (peak, -60.0f);
    auto level = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    auto lit = r.withTop (r.getBottom() - r.getHeight() * level);
    g.setGradientFill (juce::ColourGradient (colours::meterHi, r.getX(), r.getY(), colours::meterLo, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (lit, 3.0f);
}

juce::String clockText (double seconds)
{
    auto s = juce::jmax (0, (int) seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}
}
