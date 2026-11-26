#include "Widgets.h"

namespace ts
{
namespace icons
{
    juce::Path toStart()
    {
        juce::Path p;
        p.addRoundedRectangle (2.0f, 3.0f, 2.2f, 10.0f, 1.0f);
        p.addTriangle (14.0f, 3.0f, 14.0f, 13.0f, 5.5f, 8.0f);
        return p;
    }

    juce::Path stop()
    {
        juce::Path p;
        p.addRoundedRectangle (3.5f, 3.5f, 9.0f, 9.0f, 1.5f);
        return p;
    }

    juce::Path play()
    {
        juce::Path p;
        p.startNewSubPath (4.5f, 2.6f);
        p.lineTo (13.6f, 8.0f);
        p.lineTo (4.5f, 13.4f);
        p.closeSubPath();
        return p.createPathWithRoundedCorners (1.2f);
    }

    juce::Path record()
    {
        juce::Path p;
        p.addEllipse (3.0f, 3.0f, 10.0f, 10.0f);
        return p;
    }

    juce::Path gear()
    {
        juce::Path p;
        const auto c = juce::Point<float> (8.0f, 8.0f);

        for (int i = 0; i < 8; ++i)
        {
            auto a = juce::MathConstants<float>::twoPi * i / 8.0f;
            juce::Path tooth;
            tooth.addRoundedRectangle (-1.4f, -7.2f, 2.8f, 3.4f, 0.8f);
            p.addPath (tooth, juce::AffineTransform::rotation (a).translated (c));
        }

        p.addEllipse (2.9f, 2.9f, 10.2f, 10.2f);
        juce::Path hole;
        hole.addEllipse (5.6f, 5.6f, 4.8f, 4.8f);
        p.addPath (hole);
        p.setUsingNonZeroWinding (false);
        return p;
    }

    juce::Path plus()
    {
        juce::Path p;
        p.addRoundedRectangle (7.1f, 2.5f, 1.8f, 11.0f, 0.9f);
        p.addRoundedRectangle (2.5f, 7.1f, 11.0f, 1.8f, 0.9f);
        return p;
    }

    juce::Path headphones()
    {
        juce::Path p;
        p.startNewSubPath (2.5f, 10.0f);
        p.cubicTo (2.5f, 1.5f, 13.5f, 1.5f, 13.5f, 10.0f);
        juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, p);
        p.addRoundedRectangle (1.5f, 9.0f, 3.5f, 5.5f, 1.4f);
        p.addRoundedRectangle (11.0f, 9.0f, 3.5f, 5.5f, 1.4f);
        return p;
    }

    juce::Path metronome()
    {
        juce::Path body;
        body.startNewSubPath (6.2f, 1.5f);
        body.lineTo (9.8f, 1.5f);
        body.lineTo (13.0f, 14.5f);
        body.lineTo (3.0f, 14.5f);
        body.closeSubPath();
        auto p = body.createPathWithRoundedCorners (1.2f);
        juce::Path arm;
        arm.addRoundedRectangle (7.3f, 4.0f, 1.4f, 9.0f, 0.7f);
        arm.applyTransform (juce::AffineTransform::rotation (0.45f, 8.0f, 12.0f));
        juce::Path window;
        window.addRectangle (4.6f, 11.0f, 6.8f, 1.6f);
        p.addPath (window);
        p.setUsingNonZeroWinding (false);
        p.addPath (arm);
        return p;
    }

    juce::Path loop()
    {
        juce::Path p;
        p.addRoundedRectangle (2.0f, 4.5f, 12.0f, 7.0f, 3.5f);
        juce::Path stroke;
        juce::PathStrokeType (1.6f).createStrokedPath (stroke, p);
        stroke.addTriangle (8.5f, 2.2f, 8.5f, 6.8f, 11.5f, 4.5f);
        return stroke;
    }

    juce::Path tuningFork()
    {
        juce::Path u;
        u.startNewSubPath (5.0f, 1.5f);
        u.lineTo (5.0f, 7.5f);
        u.quadraticTo (5.0f, 10.0f, 8.0f, 10.0f);
        u.quadraticTo (11.0f, 10.0f, 11.0f, 7.5f);
        u.lineTo (11.0f, 1.5f);
        juce::Path p;
        juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, u);
        p.addRoundedRectangle (7.15f, 9.5f, 1.7f, 5.5f, 0.85f);
        return p;
    }

    juce::Path punch()
    {
        juce::Path p;
        p.addRoundedRectangle (1.5f, 3.0f, 1.6f, 10.0f, 0.8f);
        p.addRoundedRectangle (12.9f, 3.0f, 1.6f, 10.0f, 0.8f);
        p.addEllipse (5.0f, 5.0f, 6.0f, 6.0f);
        return p;
    }

    juce::Path cross()
    {
        juce::Path p;
        p.addRoundedRectangle (7.2f, 2.5f, 1.6f, 11.0f, 0.8f);
        p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4.0f, 8.0f, 8.0f));
        juce::Path q;
        q.addRoundedRectangle (7.2f, 2.5f, 1.6f, 11.0f, 0.8f);
        q.applyTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::pi / 4.0f, 8.0f, 8.0f));
        p.addPath (q);
        return p;
    }
}

//==============================================================================
IconButton::IconButton (const juce::String& name, juce::Path i, Style s)
    : juce::Button (name), icon (std::move (i)), style (s)
{
    setWantsKeyboardFocus (false);
    setTooltip (name);
}

void IconButton::setIcon (juce::Path p)
{
    icon = std::move (p);
    repaint();
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat();
    auto on = getToggleState();
    juce::Colour bg = juce::Colours::transparentBlack, fg = colours::text;

    switch (style)
    {
        case Style::primary: bg = juce::Colours::white; fg = colours::indigo; break;
        case Style::record:  bg = on ? colours::record : juce::Colours::transparentBlack;
                             fg = on ? juce::Colours::white : colours::record; break;
        case Style::plain:   fg = on ? colours::accent : colours::text; break;
    }

    if (down)        bg = bg.isTransparent() ? colours::line2 : bg.darker (0.15f);
    else if (over)   bg = bg.isTransparent() ? colours::raised2 : bg.brighter (0.08f);

    if (! isEnabled())
        fg = fg.withMultipliedAlpha (0.4f);

    g.setColour (bg);
    g.fillRoundedRectangle (r, 6.0f);

    auto iconArea = r.withSizeKeepingCentre (14.0f, 14.0f);
    g.setColour (fg);
    g.fillPath (icon, juce::RectanglePlacement (juce::RectanglePlacement::centred)
                          .getTransformToFit (juce::Rectangle<float> (0, 0, 16, 16), iconArea));
}

//==============================================================================
PillToggle::PillToggle (const juce::String& text, juce::Path i) : juce::Button (text), icon (std::move (i))
{
    setWantsKeyboardFocus (false);
    setClickingTogglesState (true);
}

void PillToggle::setDetail (const juce::String& d)
{
    if (d != detail)
    {
        detail = d;
        repaint();
    }
}

namespace
{
    juce::Font pillFont()        { return fonts::ui (11.5f, fonts::Weight::semibold); }
    juce::Font pillDetailFont()  { return fonts::mono (11.0f, fonts::Weight::medium); }
}

void PillToggle::setCompact (bool c)
{
    if (c != compact)
    {
        compact = c;
        repaint();
    }
}

int PillToggle::idealWidth() const
{
    if (compact)
        return 34;

    auto w = 12 + 14 + 6 + juce::GlyphArrangement::getStringWidthInt (pillFont(), getButtonText()) + 14;

    if (detail.isNotEmpty())
        w += 18 + juce::GlyphArrangement::getStringWidthInt (pillDetailFont(), detail);

    return w;
}

juce::Rectangle<int> PillToggle::detailArea() const
{
    if (detail.isEmpty() || compact)
        return {};

    auto w = juce::GlyphArrangement::getStringWidthInt (pillDetailFont(), detail) + 18;
    return getLocalBounds().removeFromRight (w);
}

void PillToggle::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    auto on = getToggleState();
    auto bg = on ? colours::accent.withAlpha (0.16f) : (over ? colours::raised2 : colours::raised);

    if (down)
        bg = bg.brighter (0.1f);

    g.setColour (bg);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? colours::accent : colours::line);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    auto content = getLocalBounds().reduced (12, 0);
    auto iconArea = (compact ? getLocalBounds() : content.removeFromLeft (14)).withSizeKeepingCentre (14, 14).toFloat();
    g.setColour (on ? colours::accent.brighter (0.3f) : colours::dim);
    g.fillPath (icon, juce::RectanglePlacement (juce::RectanglePlacement::centred)
                          .getTransformToFit (juce::Rectangle<float> (0, 0, 16, 16), iconArea));
    if (compact)
        return;

    content.removeFromLeft (6);

    if (detail.isNotEmpty())
    {
        auto d = detailArea().withTrimmedRight (12);
        g.setColour (on ? colours::dim : colours::faint);
        g.setFont (pillDetailFont());
        g.drawText (detail, d, juce::Justification::centredRight);
        content.setRight (d.getX() - 6);
    }

    g.setColour (on ? colours::text : colours::dim);
    g.setFont (pillFont());
    g.drawText (getButtonText(), content, juce::Justification::centredLeft);
}

//==============================================================================
Toggle::Toggle (const juce::String& text, juce::Colour on, juce::Colour onT)
    : juce::Button (text), onColour (on), onText (onT)
{
    setWantsKeyboardFocus (false);
}

void Toggle::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto size = (float) juce::jmin (getWidth(), getHeight()) - 1.0f;
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre (size, size);
    auto on = getToggleState();

    if (on)
    {
        // Lit: a solid circle; record also glows, since it is the one state that must never be missed.
        if (onColour == colours::record)
        {
            juce::Path p;
            p.addEllipse (r);
            juce::DropShadow (onColour.withAlpha (0.7f), 8, {}).drawForPath (g, p);
        }

        g.setColour (down ? onColour.darker (0.15f) : onColour);
        g.fillEllipse (r);
    }
    else
    {
        g.setColour (down ? colours::line2 : over ? colours::raised2 : juce::Colours::transparentBlack);
        g.fillEllipse (r);
        g.setColour (over ? colours::faint : colours::line2);
        g.drawEllipse (r.reduced (0.5f), 1.0f);
    }

    g.setColour (on ? onText : (isEnabled() ? (over ? colours::text : colours::dim) : colours::faint));
    g.setFont (fonts::ui (9.5f, fonts::Weight::bold));
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
float meterProportion (float db)
{
    if (db <= -60.0f)
        return 0.0f;

    // -60..-18 dB uses the bottom 40%, -18..+3 dB the top 60%.
    if (db < -18.0f)
        return 0.4f * (db + 60.0f) / 42.0f;

    return juce::jmin (1.0f, 0.4f + 0.6f * (db + 18.0f) / 21.0f);
}

LevelMeter::LevelMeter (Orientation o, int n) : orientation (o), numChannels (juce::jlimit (1, 2, n))
{
    setInterceptsMouseClicks (false, false);
}

LevelMeter::~LevelMeter()
{
    attach (nullptr, nullptr);
}

void LevelMeter::attach (te::LevelMeasurer* m, te::Plugin::Ptr owner)
{
    if (measurer != nullptr)
        measurer->removeClient (client);

    measurer = m;
    ownerPlugin = std::move (owner);
    levels[0] = levels[1] = -100.0f;
    holds[0] = holds[1] = PeakHold();

    if (measurer != nullptr)
    {
        measurer->addClient (client);
        startTimerHz (30);
    }
    else
    {
        stopTimer();
    }

    repaint();
}

void LevelMeter::timerCallback()
{
    bool changed = false;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto incoming = client.getAndClearAudioLevel (ch).dB;
        auto decayed = levels[ch] - 1.5f; // ~45 dB/s fall at 30 Hz
        auto next = juce::jmax (incoming, decayed, -100.0f);

        auto heldBefore = holds[ch].value();
        holds[ch].push (next, juce::Time::getMillisecondCounterHiRes() / 1000.0);

        if (std::abs (next - levels[ch]) > 0.05f || std::abs (holds[ch].value() - heldBefore) > 0.05f)
        {
            levels[ch] = next;
            changed = true;
        }
    }

    if (changed)
        repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto horizontal = orientation == Orientation::horizontal;
    auto gap = 2.0f;
    auto laneSize = ((horizontal ? r.getHeight() : r.getWidth()) - gap * (numChannels - 1)) / numChannels;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto lane = horizontal ? juce::Rectangle<float> (r.getX(), r.getY() + ch * (laneSize + gap), r.getWidth(), laneSize)
                               : juce::Rectangle<float> (r.getX() + ch * (laneSize + gap), r.getY(), laneSize, r.getHeight());
        g.setColour (horizontal ? colours::raised2 : colours::well);
        g.fillRoundedRectangle (lane, 1.5f);

        auto p = meterProportion (levels[ch]);

        // Peak-hold tick on the vertical meters, drawn last so the bar never hides it
        auto drawHold = [&]
        {
            if (! horizontal)
                if (auto held = meterProportion (holds[ch].value()); held > 0.0f)
                {
                    g.setColour (holds[ch].value() > -0.1f ? colours::record : colours::text.withAlpha (0.85f));
                    g.fillRect (lane.getX(), lane.getBottom() - lane.getHeight() * held - 1.0f, lane.getWidth(), 1.5f);
                }
        };

        if (p <= 0.0f)
        {
            drawHold();
            continue;
        }

        auto length = horizontal ? lane.getWidth() : lane.getHeight();
        auto lit = length * p;
        auto pLo = meterProportion (-12.0f), pHi = meterProportion (-3.0f);

        auto segment = [&] (float from, float to, juce::Colour c)
        {
            if (lit <= from * length)
                return;

            auto a = from * length, b = juce::jmin (lit, to * length);
            g.setColour (c);

            if (horizontal)
                g.fillRect (juce::Rectangle<float> (lane.getX() + a, lane.getY(), b - a, lane.getHeight()));
            else
                g.fillRect (juce::Rectangle<float> (lane.getX(), lane.getBottom() - b, lane.getWidth(), b - a));
        };

        segment (0.0f, pLo, colours::meterLo);
        segment (pLo, pHi, colours::meterMid);
        segment (pHi, 1.0f, colours::meterHi);

        if (! horizontal)
        {
            // Segment the vertical meters like the logo's bars.
            g.setColour (colours::well);

            for (float yy = lane.getBottom() - 4.0f; yy > lane.getY(); yy -= 4.0f)
                g.fillRect (lane.getX(), yy, lane.getWidth(), 1.0f);
        }

        drawHold();
    }
}
}
