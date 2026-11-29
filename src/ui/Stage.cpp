#include "Stage.h"
#include "Widgets.h"

namespace ts::stage
{
void paintBackdrop (juce::Graphics& g, juce::Rectangle<int> area)
{
    auto r = area.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a0b45), r.getX(), r.getY(), colours::base, r.getX(), r.getBottom(), false));
    g.fillRect (r);

    // Two soft lights: violet high on the left, pink low on the right.
    auto glow = [&] (juce::Point<float> c, float radius, juce::Colour colour)
    {
        juce::ColourGradient grad (colour, c.x, c.y, colour.withAlpha (0.0f), c.x + radius, c.y, true);
        g.setGradientFill (grad);
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c));
    };

    glow ({ r.getX() + r.getWidth() * 0.18f, r.getY() + r.getHeight() * 0.12f }, r.getWidth() * 0.45f, colours::accent.withAlpha (0.22f));
    glow ({ r.getRight() - r.getWidth() * 0.12f, r.getBottom() - r.getHeight() * 0.18f }, r.getWidth() * 0.40f, colours::pink.withAlpha (0.13f));
}

void paintGlass (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setColour (juce::Colours::white.withAlpha (0.055f));
    g.fillRoundedRectangle (r, radius);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), r.getX(), r.getY(),
                                             juce::Colours::transparentWhite, r.getX(), r.getY() + juce::jmin (60.0f, r.getHeight()), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

juce::ColourGradient brandGradient (juce::Rectangle<float> r)
{
    return juce::ColourGradient (colours::accent, r.getX(), r.getCentreY(), colours::pink, r.getRight(), r.getCentreY(), false);
}

juce::Path icon (const juce::String& name)
{
    juce::Path p;

    if (name == "play")   return icons::play();
    if (name == "stop")   return icons::stop();
    if (name == "record") return icons::record();
    if (name == "headphones") return icons::headphones();

    if (name == "pause")
    {
        p.addRoundedRectangle (4.0f, 3.0f, 3.0f, 10.0f, 1.0f);
        p.addRoundedRectangle (9.0f, 3.0f, 3.0f, 10.0f, 1.0f);
    }
    else if (name == "mic")
    {
        p.addRoundedRectangle (5.5f, 1.5f, 5.0f, 8.5f, 2.5f);
        juce::Path arc;
        arc.addCentredArc (8.0f, 7.5f, 4.6f, 4.6f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, true);
        juce::PathStrokeType (1.4f).createStrokedPath (arc, arc);
        p.addPath (arc);
        p.addRectangle (7.3f, 12.0f, 1.4f, 2.5f);
        p.addRoundedRectangle (5.0f, 14.0f, 6.0f, 1.4f, 0.7f);
    }
    else if (name == "note")
    {
        p.addEllipse (2.5f, 10.0f, 5.0f, 4.0f);
        p.addEllipse (9.0f, 8.5f, 5.0f, 4.0f);
        p.addRectangle (6.2f, 3.0f, 1.3f, 9.0f);
        p.addRectangle (12.7f, 1.5f, 1.3f, 9.0f);
        juce::Path beam;
        beam.startNewSubPath (6.2f, 3.0f); beam.lineTo (14.0f, 1.5f); beam.lineTo (14.0f, 3.6f); beam.lineTo (6.2f, 5.1f); beam.closeSubPath();
        p.addPath (beam);
    }
    else if (name == "link")
    {
        juce::Path a, b;
        a.addRoundedRectangle (1.5f, 5.5f, 8.0f, 5.0f, 2.5f);
        b.addRoundedRectangle (6.5f, 5.5f, 8.0f, 5.0f, 2.5f);
        juce::PathStrokeType (1.5f).createStrokedPath (a, a);
        juce::PathStrokeType (1.5f).createStrokedPath (b, b);
        p.addPath (a);
        p.addPath (b);
    }
    else if (name == "wave")
    {
        const float h[] = { 4, 8, 12, 7, 10, 5 };
        for (int i = 0; i < 6; ++i)
            p.addRoundedRectangle (1.5f + i * 2.3f, 8.0f - h[i] / 2.0f, 1.5f, h[i], 0.75f);
    }
    else if (name == "lyrics")
    {
        p.addRoundedRectangle (2.0f, 3.0f, 12.0f, 1.6f, 0.8f);
        p.addRoundedRectangle (2.0f, 7.2f, 9.0f, 1.6f, 0.8f);
        p.addRoundedRectangle (2.0f, 11.4f, 11.0f, 1.6f, 0.8f);
    }
    else if (name == "sparkle")
    {
        auto star = [&] (float cx, float cy, float s)
        {
            juce::Path st;
            st.startNewSubPath (cx, cy - s);
            st.quadraticTo (cx, cy, cx + s, cy);
            st.quadraticTo (cx, cy, cx, cy + s);
            st.quadraticTo (cx, cy, cx - s, cy);
            st.quadraticTo (cx, cy, cx, cy - s);
            st.closeSubPath();
            p.addPath (st);
        };
        star (6.5f, 8.5f, 5.5f);
        star (12.5f, 3.5f, 2.6f);
    }
    else if (name == "download")
    {
        p.addRectangle (7.3f, 1.5f, 1.4f, 8.0f);
        p.addTriangle (3.8f, 7.0f, 12.2f, 7.0f, 8.0f, 11.5f);
        p.addRoundedRectangle (2.0f, 13.0f, 12.0f, 1.5f, 0.75f);
    }
    else if (name == "check")
    {
        juce::Path c;
        c.startNewSubPath (3.0f, 8.5f); c.lineTo (6.6f, 12.0f); c.lineTo (13.0f, 4.5f);
        juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, c);
    }
    else if (name == "external")
    {
        // A box with an arrow leaving it: opens somewhere else.
        juce::Path box;
        box.startNewSubPath (7.0f, 3.0f);
        box.lineTo (3.0f, 3.0f);
        box.lineTo (3.0f, 13.0f);
        box.lineTo (13.0f, 13.0f);
        box.lineTo (13.0f, 9.0f);
        box.startNewSubPath (9.0f, 2.5f);
        box.lineTo (13.5f, 2.5f);
        box.lineTo (13.5f, 7.0f);
        box.startNewSubPath (13.3f, 2.7f);
        box.lineTo (7.5f, 8.5f);
        juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, box);
    }
    else if (name == "plus")
    {
        p.addRoundedRectangle (7.2f, 2.5f, 1.6f, 11.0f, 0.8f);
        p.addRoundedRectangle (2.5f, 7.2f, 11.0f, 1.6f, 0.8f);
    }
    else if (name == "studio")
    {
        p.addRoundedRectangle (2.0f, 3.0f, 2.0f, 10.0f, 1.0f);
        p.addRoundedRectangle (7.0f, 3.0f, 2.0f, 10.0f, 1.0f);
        p.addRoundedRectangle (12.0f, 3.0f, 2.0f, 10.0f, 1.0f);
        p.addRoundedRectangle (0.8f, 9.0f, 4.4f, 2.2f, 1.0f);
        p.addRoundedRectangle (5.8f, 5.0f, 4.4f, 2.2f, 1.0f);
        p.addRoundedRectangle (10.8f, 7.0f, 4.4f, 2.2f, 1.0f);
    }
    else if (name == "export")
    {
        p.addRectangle (7.3f, 4.5f, 1.4f, 7.5f);
        p.addTriangle (3.8f, 5.5f, 12.2f, 5.5f, 8.0f, 1.0f);
        juce::Path tray;
        tray.startNewSubPath (2.0f, 9.0f); tray.lineTo (2.0f, 14.0f); tray.lineTo (14.0f, 14.0f); tray.lineTo (14.0f, 9.0f);
        juce::PathStrokeType (1.5f).createStrokedPath (tray, tray);
        p.addPath (tray);
    }
    else if (name == "earlier" || name == "later")
    {
        auto left = name == "earlier";
        p.addTriangle (left ? 3.0f : 13.0f, 8.0f, left ? 9.0f : 7.0f, 3.5f, left ? 9.0f : 7.0f, 12.5f);
        p.addRoundedRectangle (left ? 8.0f : 3.0f, 7.2f, 5.0f, 1.6f, 0.8f);
    }

    return p;
}

void drawIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, juce::Colour colour)
{
    auto p = icon (name);
    g.setColour (colour);
    g.fillPath (p, p.getTransformToScaleToFit (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ 8.0f, 8.0f }), true)
                       .followedBy (juce::AffineTransform::scale (area.getWidth() / 16.0f, area.getHeight() / 16.0f))
                       .translated (area.getX(), area.getY()));
}

void style (juce::Button& b, const juce::String& s, const juce::String& iconName)
{
    b.getProperties().set ("style", s);
    b.getProperties().set ("icon", iconName);
    b.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    b.setWantsKeyboardFocus (false);
}

//==============================================================================
void StageLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    auto s = b.getProperties()["style"].toString();

    if (s.isEmpty())
    {
        Theme::drawButtonBackground (g, b, bg, over, down);
        return;
    }

    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto radius = r.getHeight() / 2.0f;
    auto alpha = b.isEnabled() ? 1.0f : 0.4f;

    if (s == "primary")
    {
        auto grad = brandGradient (r);
        grad.multiplyOpacity (alpha);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);

        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.18f : 0.10f));
            g.fillRoundedRectangle (r, radius);
        }
    }
    else if (s == "danger")
    {
        g.setColour (colours::record.withMultipliedAlpha (alpha * (down ? 0.85f : 1.0f)));
        g.fillRoundedRectangle (r, radius);
    }
    else   // glass
    {
        g.setColour (juce::Colours::white.withAlpha ((down ? 0.16f : over ? 0.11f : 0.065f) * alpha));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colours::white.withAlpha ((over ? 0.22f : 0.12f) * alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }
}

juce::Font StageLook::getTextButtonFont (juce::TextButton& b, int h)
{
    if (b.getProperties()["style"].toString().isEmpty())
        return Theme::getTextButtonFont (b, h);

    return fonts::ui (juce::jlimit (11.5f, 15.0f, h * 0.36f), fonts::Weight::semibold);
}

void StageLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    if (b.getProperties()["style"].toString().isEmpty())
    {
        Theme::drawButtonText (g, b, over, down);
        return;
    }

    auto font = getTextButtonFont (b, b.getHeight());
    auto iconName = b.getProperties()["icon"].toString();
    auto text = b.getButtonText();
    auto colour = juce::Colours::white.withAlpha (b.isEnabled() ? 0.95f : 0.45f);
    auto iconSize = font.getHeight() * 1.05f;
    auto textWidth = juce::GlyphArrangement::getStringWidth (font, text);
    auto gap = iconName.isNotEmpty() && text.isNotEmpty() ? 8.0f : 0.0f;
    auto total = (iconName.isNotEmpty() ? iconSize : 0.0f) + gap + textWidth;
    auto x = (b.getWidth() - total) / 2.0f;

    if (iconName.isNotEmpty())
    {
        drawIcon (g, iconName, { x, (b.getHeight() - iconSize) / 2.0f, iconSize, iconSize }, colour);
        x += iconSize + gap;
    }

    g.setColour (colour);
    g.setFont (font);
    g.drawText (text, juce::Rectangle<float> (x, 0.0f, textWidth + 2.0f, (float) b.getHeight()), juce::Justification::centredLeft, false);
}

void StageLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (1.0f);
    g.setColour (juce::Colours::white.withAlpha (box.isMouseOver (true) ? 0.10f : 0.065f));
    g.fillRoundedRectangle (r, r.getHeight() / 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() / 2.0f, 1.0f);

    auto iconName = box.getProperties()["icon"].toString();
    if (iconName.isNotEmpty())
        drawIcon (g, iconName, juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ r.getX() + r.getHeight() / 2.0f + 4.0f, r.getCentreY() }), colours::text);

    juce::Path arrow;
    auto ax = r.getRight() - 18.0f, ay = r.getCentreY();
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (colours::dim);
    g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void StageLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    auto left = box.getProperties()["icon"].toString().isNotEmpty() ? box.getHeight() / 2 + 16 : 16;
    label.setBounds (left, 0, box.getWidth() - left - 30, box.getHeight());
    label.setFont (fonts::ui (13.5f, fonts::Weight::medium));
    label.setColour (juce::Label::textColourId, colours::text);
}

void StageLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                  juce::Slider::SliderStyle, juce::Slider& s)
{
    auto track = juce::Rectangle<float> ((float) x, y + h / 2.0f - 2.5f, (float) w, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRoundedRectangle (track, 2.5f);

    auto filled = track.withRight (juce::jmax (track.getX() + 5.0f, pos));
    g.setGradientFill (brandGradient (track));
    g.fillRoundedRectangle (filled, 2.5f);

    auto thumb = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ pos, track.getCentreY() });
    g.setColour (colours::accent.withAlpha (s.isMouseOverOrDragging() ? 0.45f : 0.25f));
    g.fillEllipse (thumb.expanded (5.0f));
    g.setColour (juce::Colours::white);
    g.fillEllipse (thumb);
}

void StageLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    // A switch, then its label.
    auto on = b.getToggleState();
    auto sw = juce::Rectangle<float> (40.0f, 22.0f).withCentre ({ 21.0f, b.getHeight() / 2.0f });

    if (on)
        g.setGradientFill (brandGradient (sw));
    else
        g.setColour (juce::Colours::white.withAlpha (over ? 0.20f : 0.14f));

    g.fillRoundedRectangle (sw, 11.0f);
    auto knob = juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ on ? sw.getRight() - 11.0f : sw.getX() + 11.0f, sw.getCentreY() });
    g.setColour (juce::Colours::white.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.fillEllipse (knob);

    g.setColour (colours::text.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (fonts::ui (13.5f, fonts::Weight::medium));
    g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (50), juce::Justification::centredLeft, true);
}

void StageLook::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    g.setColour (juce::Colours::white.withAlpha (0.065f));
    g.fillRoundedRectangle (r, juce::jmin (r.getHeight() / 2.0f, 22.0f));
}

void StageLook::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    g.setColour (e.hasKeyboardFocus (true) ? colours::accent : juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r, juce::jmin (r.getHeight() / 2.0f, 22.0f), e.hasKeyboardFocus (true) ? 1.5f : 1.0f);
}

//==============================================================================
RoundButton::RoundButton (Kind k) : juce::Button (k == Kind::play ? "Play" : "Record"), kind (k)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (false);
}

void RoundButton::setActive (bool a)
{
    if (a == active)
        return;

    active = a;

    if (active && kind == Kind::record) startTimerHz (30);
    else                                stopTimer();

    repaint();
}

void RoundButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat();
    auto d = juce::jmin (r.getWidth(), r.getHeight()) - 8.0f;
    auto circle = juce::Rectangle<float> (d, d).withCentre (r.getCentre());

    if (kind == Kind::record)
    {
        // A soft red halo, which breathes while recording.
        auto pulse = active ? 0.5f + 0.5f * std::sin (phase * juce::MathConstants<float>::twoPi * 0.5f) : 0.0f;
        g.setColour (colours::record.withAlpha (0.18f + 0.22f * pulse));
        g.fillEllipse (circle.expanded (3.0f + 3.0f * pulse));
        g.setColour (colours::record.withMultipliedBrightness (down ? 0.85f : over ? 1.1f : 1.0f));
        g.fillEllipse (circle);
        drawIcon (g, active ? "stop" : "record", circle.withSizeKeepingCentre (d * 0.36f, d * 0.36f), juce::Colours::white);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillEllipse (circle.expanded (3.0f));
        g.setColour (juce::Colours::white.withMultipliedBrightness (down ? 0.85f : 1.0f));
        g.fillEllipse (circle);
        drawIcon (g, active ? "pause" : "play", circle.withSizeKeepingCentre (d * 0.38f, d * 0.38f).translated (active ? 0.0f : d * 0.03f, 0.0f), colours::indigo);
    }
}
}
