#include "Widgets.h"

namespace ts::mobile
{
using namespace colours;
using fonts::Weight;

MobileLook::MobileLook()
{
    setColour (juce::AlertWindow::backgroundColourId, raised);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, line2);
    setColour (juce::TextEditor::backgroundColourId, well);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, line2);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::ComboBox::backgroundColourId, raised2);
    setColour (juce::ComboBox::outlineColourId, line2);
    setColour (juce::PopupMenu::backgroundColourId, raised);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.35f));
}

void MobileLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto radius = r.getHeight() / 2.0f;
    auto* pill = dynamic_cast<PillButton*> (&b);
    auto primary = pill != nullptr && pill->primary;
    auto on = b.getToggleState();

    if (primary || on)
    {
        juce::ColourGradient grad (accent.brighter (0.15f), r.getX(), r.getY(), indigo.brighter (0.3f), r.getRight(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);
    }
    else
    {
        g.setColour (raised2);
        g.fillRoundedRectangle (r, radius);
        g.setColour (line2);
        g.drawRoundedRectangle (r, radius, 1.0f);
    }

    if (down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (r, radius);
    }

    if (! b.isEnabled())
    {
        g.setColour (base.withAlpha (0.5f));
        g.fillRoundedRectangle (r, radius);
    }
}

juce::Font MobileLook::getTextButtonFont (juce::TextButton&, int h)
{
    return fonts::ui (juce::jlimit (13.0f, 17.0f, (float) h * 0.38f), Weight::semibold);
}

void MobileLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                   juce::Slider::SliderStyle, juce::Slider& s)
{
    auto cy = (float) y + (float) h / 2.0f;
    auto track = juce::Rectangle<float> ((float) x, cy - 3.0f, (float) w, 6.0f);
    g.setColour (well);
    g.fillRoundedRectangle (track, 3.0f);

    auto filled = track.withRight (pos);
    juce::ColourGradient grad (indigo.brighter (0.4f), track.getX(), cy, accent.brighter (0.2f), pos, cy, false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (filled, 3.0f);

    auto thumb = juce::Rectangle<float> (22.0f, 22.0f).withCentre ({ pos, cy });
    g.setColour (s.isEnabled() ? faderCap : dim);
    g.fillEllipse (thumb);
    g.setColour (accent);
    g.drawEllipse (thumb.reduced (1.0f), 2.0f);
}

void MobileLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    // A switch on the right, the label on the left.
    auto r = b.getLocalBounds().toFloat();
    auto sw = juce::Rectangle<float> (48.0f, 28.0f).withCentre ({ r.getRight() - 28.0f, r.getCentreY() });
    auto on = b.getToggleState();

    g.setColour (on ? accent : well);
    g.fillRoundedRectangle (sw, 14.0f);
    g.setColour (on ? accent.brighter (0.3f) : line2);
    g.drawRoundedRectangle (sw, 14.0f, 1.0f);
    g.setColour (faderCap);
    g.fillEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre ({ on ? sw.getRight() - 14.0f : sw.getX() + 14.0f, sw.getCentreY() }));

    g.setColour (text);
    g.setFont (fonts::ui (16.0f, Weight::medium));
    g.drawText (b.getButtonText(), r.withTrimmedRight (64.0f).withTrimmedLeft (6.0f), juce::Justification::centredLeft);   // in line with the slider labels
}

juce::Font MobileLook::getPopupMenuFont()                { return fonts::ui (17.0f, Weight::medium); }
juce::Font MobileLook::getAlertWindowMessageFont()       { return fonts::ui (16.0f); }
juce::Font MobileLook::getAlertWindowTitleFont()         { return fonts::ui (19.0f, Weight::bold); }
juce::Font MobileLook::getComboBoxFont (juce::ComboBox&) { return fonts::ui (16.0f, Weight::medium); }

void MobileLook::getIdealPopupMenuItemSizeWithOptions (const juce::String& t, bool isSeparator, int standardHeight,
                                                       int& idealWidth, int& idealHeight, const juce::PopupMenu::Options& o)
{
    Theme::getIdealPopupMenuItemSizeWithOptions (t, isSeparator, standardHeight, idealWidth, idealHeight, o);

    if (! isSeparator)
        idealHeight = juce::jmax (idealHeight, 48);   // a thumb, not a cursor

    idealWidth = juce::jmax (idealWidth, 220);
}

//==============================================================================
PillButton::PillButton (const juce::String& t, bool p) : juce::TextButton (t), primary (p)
{
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, colours::text);
}

IconButton::IconButton (Icon i, juce::Colour f, juce::Colour k) : juce::Button ({}), icon (i), fill (f), ink (k) {}

juce::Path IconButton::pathFor (Icon icon, juce::Rectangle<float> r)
{
    juce::Path p;
    auto c = r.getCentre();
    auto s = juce::jmin (r.getWidth(), r.getHeight());

    switch (icon)
    {
        case Icon::play:
            p.addTriangle (c.x - s * 0.28f, c.y - s * 0.34f, c.x - s * 0.28f, c.y + s * 0.34f, c.x + s * 0.36f, c.y);
            break;
        case Icon::pause:
            p.addRoundedRectangle (c.x - s * 0.28f, c.y - s * 0.32f, s * 0.18f, s * 0.64f, s * 0.04f);
            p.addRoundedRectangle (c.x + s * 0.10f, c.y - s * 0.32f, s * 0.18f, s * 0.64f, s * 0.04f);
            break;
        case Icon::record:
            p.addEllipse (juce::Rectangle<float> (s * 0.56f, s * 0.56f).withCentre (c));
            break;
        case Icon::stop:
            p.addRoundedRectangle (juce::Rectangle<float> (s * 0.46f, s * 0.46f).withCentre (c), s * 0.08f);
            break;
        case Icon::back:
        case Icon::chevron:
        {
            auto dir = icon == Icon::back ? 1.0f : -1.0f;
            p.startNewSubPath (c.x + dir * s * 0.12f, c.y - s * 0.24f);
            p.lineTo (c.x - dir * s * 0.12f, c.y);
            p.lineTo (c.x + dir * s * 0.12f, c.y + s * 0.24f);
            p = [&] { juce::Path out; juce::PathStrokeType (s * 0.08f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (out, p); return out; }();
            break;
        }
        case Icon::share:
        {
            juce::Path lines;
            auto a = juce::Point<float> (c.x + s * 0.2f, c.y - s * 0.24f), b = juce::Point<float> (c.x - s * 0.2f, c.y), d = juce::Point<float> (c.x + s * 0.2f, c.y + s * 0.24f);
            lines.startNewSubPath (a); lines.lineTo (b); lines.lineTo (d);
            juce::PathStrokeType (s * 0.06f).createStrokedPath (p, lines);
            for (auto pt : { a, b, d })
                p.addEllipse (juce::Rectangle<float> (s * 0.2f, s * 0.2f).withCentre (pt));
            break;
        }
        case Icon::mic:
        {
            p.addRoundedRectangle (juce::Rectangle<float> (s * 0.22f, s * 0.38f).withCentre ({ c.x, c.y - s * 0.08f }), s * 0.11f);
            juce::Path arc;
            arc.addCentredArc (c.x, c.y - s * 0.04f, s * 0.2f, s * 0.2f, 0.0f, juce::MathConstants<float>::pi * 0.5f, juce::MathConstants<float>::pi * 1.5f, true);
            arc.startNewSubPath (c.x, c.y + s * 0.16f);
            arc.lineTo (c.x, c.y + s * 0.3f);
            juce::Path stroked;
            juce::PathStrokeType (s * 0.06f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, arc);
            p.addPath (stroked);
            break;
        }
        case Icon::sliders:
            for (int i = 0; i < 3; ++i)
            {
                auto y = c.y + (float) (i - 1) * s * 0.22f;
                p.addRoundedRectangle (c.x - s * 0.3f, y - s * 0.03f, s * 0.6f, s * 0.06f, s * 0.03f);
                p.addEllipse (juce::Rectangle<float> (s * 0.16f, s * 0.16f).withCentre ({ c.x + (float) (i == 1 ? -1 : 1) * s * 0.12f, y }));
            }
            break;
        case Icon::plus:
            p.addRoundedRectangle (c.x - s * 0.04f, c.y - s * 0.28f, s * 0.08f, s * 0.56f, s * 0.04f);
            p.addRoundedRectangle (c.x - s * 0.28f, c.y - s * 0.04f, s * 0.56f, s * 0.08f, s * 0.04f);
            break;
        case Icon::close:
        {
            juce::Path x;
            x.startNewSubPath (c.x - s * 0.2f, c.y - s * 0.2f); x.lineTo (c.x + s * 0.2f, c.y + s * 0.2f);
            x.startNewSubPath (c.x + s * 0.2f, c.y - s * 0.2f); x.lineTo (c.x - s * 0.2f, c.y + s * 0.2f);
            juce::PathStrokeType (s * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, x);
            break;
        }
        case Icon::search:
        {
            juce::Path m;
            m.addEllipse (juce::Rectangle<float> (s * 0.36f, s * 0.36f).withCentre ({ c.x - s * 0.06f, c.y - s * 0.06f }));
            m.startNewSubPath (c.x + s * 0.1f, c.y + s * 0.1f); m.lineTo (c.x + s * 0.26f, c.y + s * 0.26f);
            juce::PathStrokeType (s * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, m);
            break;
        }
        case Icon::trash:
            p.addRoundedRectangle (c.x - s * 0.18f, c.y - s * 0.14f, s * 0.36f, s * 0.42f, s * 0.05f);
            p.addRoundedRectangle (c.x - s * 0.26f, c.y - s * 0.26f, s * 0.52f, s * 0.07f, s * 0.03f);
            p.addRoundedRectangle (c.x - s * 0.08f, c.y - s * 0.33f, s * 0.16f, s * 0.08f, s * 0.03f);
            break;
    }

    return p;
}

void IconButton::paintButton (juce::Graphics& g, bool, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    auto circle = juce::Rectangle<float> (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight())).withCentre (r.getCentre());

    if (! fill.isTransparent())
    {
        g.setColour (fill);
        g.fillEllipse (circle);
    }

    if (down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.fillEllipse (circle);
    }

    g.setColour (isEnabled() ? ink : ink.withAlpha (0.35f));
    g.fillPath (pathFor (icon, circle.reduced (circle.getWidth() * 0.12f)));
}

//==============================================================================
LevelRow::LevelRow (const juce::String& l, double min, double max, double value, const juce::String& u) : label (l), unit (u)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRange (min, max, 0.1);
    slider.setValue (value, juce::dontSendNotification);
    slider.setDoubleClickReturnValue (true, 0.0);
    slider.onValueChange = [this] { repaint(); if (onChange) onChange (slider.getValue()); };
    addAndMakeVisible (slider);
}

void LevelRow::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (24).reduced (4, 0));
}

void LevelRow::paint (juce::Graphics& g)
{
    auto top = getLocalBounds().removeFromTop (24).reduced (6, 0);
    g.setColour (dim);
    g.setFont (fonts::ui (14.0f, Weight::medium));
    g.drawText (label, top, juce::Justification::centredLeft);

    auto v = slider.getValue();
    auto shown = unit == " dB" && v <= slider.getMinimum() + 0.05 ? juce::String ("Off") : juce::String (v, unit == " dB" ? 1 : 0) + unit;
    g.setFont (fonts::mono (13.0f));
    g.drawText (shown, top, juce::Justification::centredRight);
}

//==============================================================================
void ProgressRing::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (8.0f);
    auto size = juce::jmin (r.getWidth(), r.getHeight());
    auto ring = juce::Rectangle<float> (size, size).withCentre (r.getCentre());
    auto thickness = size * 0.07f;

    juce::Path bg;
    bg.addCentredArc (ring.getCentreX(), ring.getCentreY(), size / 2 - thickness, size / 2 - thickness, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
    g.setColour (well);
    g.strokePath (bg, juce::PathStrokeType (thickness));

    juce::Path arc;
    arc.addCentredArc (ring.getCentreX(), ring.getCentreY(), size / 2 - thickness, size / 2 - thickness, 0.0f, 0.0f,
                       juce::MathConstants<float>::twoPi * juce::jlimit (0.001f, 1.0f, progress), true);
    juce::ColourGradient grad (accent.brighter (0.3f), ring.getX(), ring.getY(), pink, ring.getRight(), ring.getBottom(), false);
    g.setGradientFill (grad);
    g.strokePath (arc, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (text);
    g.setFont (fonts::mono (size * 0.2f, Weight::semibold));
    g.drawText (juce::String (juce::roundToInt (progress * 100.0f)) + "%", ring, juce::Justification::centred);
}

//==============================================================================
void LevelMeter::push (float peak)
{
    level = juce::jmax (peak, level * 0.85f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (well);
    g.fillRoundedRectangle (r, r.getHeight() / 2);

    auto db = juce::Decibels::gainToDecibels (level, -60.0f);
    auto w = r.getWidth() * (float) juce::jmap ((double) db, -60.0, 0.0, 0.0, 1.0);
    juce::ColourGradient grad (meterLo, r.getX(), 0, meterHi, r.getRight(), 0, false);
    grad.addColour (0.7, meterMid);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r.withWidth (w), r.getHeight() / 2);
}

//==============================================================================
Sheet::Sheet (const juce::String& t, std::unique_ptr<juce::Component> c) : title (t), body (std::move (c))
{
    viewport.setViewedComponent (body.get(), false);
    viewport.setScrollBarsShown (false, false, true, false);   // scrolled by dragging, like any phone list
    viewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
    addAndMakeVisible (viewport);
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
}

juce::Rectangle<int> Sheet::panelBounds() const
{
    auto r = getLocalBounds();
    return r.removeFromBottom (juce::roundToInt ((float) r.getHeight() * share));
}

void Sheet::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    auto p = panelBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (p.withBottom (p.getBottom() + 24.0f), 24.0f);
    g.setColour (line2);
    g.fillRoundedRectangle (juce::Rectangle<float> (40.0f, 4.0f).withCentre ({ p.getCentreX(), p.getY() + 10.0f }), 2.0f);
    g.setColour (text);
    g.setFont (fonts::ui (20.0f, Weight::bold));
    g.drawText (title, p.withHeight (60.0f).withTrimmedLeft (20.0f).withTrimmedTop (8.0f), juce::Justification::centredLeft);
}

void Sheet::resized()
{
    auto p = panelBounds();
    auto head = p.removeFromTop (64);
    close.setBounds (head.removeFromRight (60).reduced (10).withTrimmedTop (8));
    p.removeFromBottom (safeInsets().getBottom());
    viewport.setBounds (p.reduced (12, 0));

    if (auto* column = dynamic_cast<Column*> (body.get()))
        column->layout (viewport.getWidth());
    else
        body->setSize (viewport.getWidth(), juce::jmax (body->getHeight(), viewport.getHeight()));
}

void Sheet::mouseUp (const juce::MouseEvent& e)
{
    if (e.y < panelBounds().getY() && onClose)
        onClose();
}

//==============================================================================
namespace
{
    struct Heading : juce::Component
    {
        explicit Heading (const juce::String& t) : text (t) {}
        void paint (juce::Graphics& g) override
        {
            g.setColour (colours::faint);
            g.setFont (fonts::caps (12.0f));
            g.drawText (text.toUpperCase(), getLocalBounds().reduced (6, 0).withTrimmedTop (10), juce::Justification::centredLeft);
        }
        juce::String text;
    };
}

void Column::addHeading (const juce::String& t)
{
    addOwned (std::make_unique<Heading> (t), 36);
}

void Column::layout (int width)
{
    auto h = 0;

    for (auto& r : rows)
        h += r.height + 6;

    setSize (width, h + 24);
    resized();   // setSize skips it when a rebuild comes out the same size
}

void Column::resized()
{
    auto y = 0;

    for (auto& r : rows)
    {
        r.c->setBounds (0, y, getWidth(), r.height);
        y += r.height + 6;
    }
}

//==============================================================================
void Toast::show (const juce::String& t)
{
    text = t;
    setVisible (true);
    toFront (false);
    repaint();
    startTimer (juce::jlimit (2500, 7000, 1200 + t.length() * 45));
}

void Toast::timerCallback()
{
    stopTimer();
    setVisible (false);
}

void Toast::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (raised2.withAlpha (0.97f));
    g.fillRoundedRectangle (r, 16.0f);
    g.setColour (accent.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 16.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (fonts::ui (15.0f, Weight::medium));
    g.drawFittedText (text, getLocalBounds().reduced (16, 8), juce::Justification::centred, 3);
}

//==============================================================================
juce::String formatTime (double seconds)
{
    auto s = juce::jmax (0, (int) seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

juce::BorderSize<int> safeInsets()
{
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        return d->safeAreaInsets;

    return {};
}
}
