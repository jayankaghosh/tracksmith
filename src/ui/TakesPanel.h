#pragma once

#include "Stage.h"
#include "karaoke/Takes.h"

namespace ts
{
/** Your voices beside the lyrics. On top, the live card: your voice as you hear it now (Hear yourself,
    its level and effects), outlined until you record, red and solid while you do. Below it, every
    recorded take, newest first: on or off for playback, its level, its effects, and a menu to rename,
    match to the record or delete. */
class TakesPanel : public juce::Component
{
public:
    std::function<void (int track)> onEffects, onRename, onDelete, onMatch;
    std::function<void (int track, bool on)> onSwitch;   // for the live card: Hear yourself
    std::function<void (int track, float db)> onVolume;
    std::function<void()> onVolumeDone;
    std::function<void (int track, bool on)> onEffectsSwitch;   // all of a voice's effects on or off

    static juce::Colour colourFor (int number)
    {
        static const juce::Colour palette[] { colours::accent, colours::pink, juce::Colour (0xff2dd4bf), colours::amber, juce::Colour (0xff60a5fa) };
        return palette[juce::jmax (0, number - 1) % 5];
    }

    struct State
    {
        std::vector<Take> takes;      // every take, in the order made; the live one among them
        int liveTrack = -1;
        bool recording = false, hearing = false;
        double recordedSeconds = 0.0, songSeconds = 1.0;
    };

    /** Returns true when anything shown changed. */
    bool set (State s)
    {
        juce::String key;
        for (auto& x : s.takes) key << x.track << x.name << x.start << x.end << (int) x.on << juce::roundToInt (x.volumeDb * 10.0f) << x.effects << (int) x.effectsOn << "|";
        key << s.liveTrack << (int) s.recording << (int) s.hearing << (int) s.recordedSeconds << s.songSeconds;

        if (key == lastKey)
            return false;

        lastKey = key;
        state = std::move (s);
        state.songSeconds = juce::jmax (1.0, state.songSeconds);

        // The live card first, then the recorded takes, newest first.
        cards.clear();
        int number = 0;

        for (auto& t : state.takes)
        {
            ++number;
            if (t.track == state.liveTrack) cards.insert (cards.begin(), { t, number, true });
            else if (t.recorded())          cards.insert (cards.begin() + (cards.empty() || ! cards.front().live ? 0 : 1), { t, number, false });
        }

        scroll = juce::jlimit (0, maxScroll(), scroll);
        repaint();
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        stage::paintGlass (g, getLocalBounds().toFloat(), 20.0f);
        auto head = getLocalBounds().reduced (16, 14).removeFromTop (30);

        g.setColour (colours::text);
        g.setFont (fonts::ui (16.0f, fonts::Weight::bold));
        g.drawText ("Voices", head, juce::Justification::centredLeft);

        auto recorded = (int) std::count_if (cards.begin(), cards.end(), [] (auto& c) { return ! c.live; });
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.5f));
        g.drawText (juce::String (recorded) + (recorded == 1 ? " recording" : " recordings"), head, juce::Justification::centredRight);

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (listArea());

        for (int i = 0; i < (int) cards.size(); ++i)
            paintCard (g, cards[(size_t) i], cardBounds (i));

        if (recorded == 0 && ! state.recording && ! cards.empty())
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (13.0f));
            g.drawFittedText ("Press Record and sing. Every recording is kept here as a take of its own, so someone else "
                              "can sing the same song after you.",
                              cardBounds (1).withHeight (90).reduced (6, 4), juce::Justification::topLeft, 5);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = -1;
        auto i = cardAt (e.getPosition());

        if (i < 0)
            return;

        auto& c = cards[(size_t) i];
        auto r = cardBounds (i);
        auto p = e.getPosition();

        if (sliderBounds (r).expanded (0, 6).contains (p))
        {
            dragging = c.take.track;
            dragVolume (e);
            return;
        }

        if (switchBounds (r).expanded (4).contains (p))
        {
            if (onSwitch) onSwitch (c.take.track, c.live ? ! state.hearing : ! c.take.on);
            return;
        }

        if (fxSwitchBounds (r).expanded (4).contains (p))
        {
            if (onEffectsSwitch) onEffectsSwitch (c.take.track, ! c.take.effectsOn);
            return;
        }

        if (effectsBounds (r).contains (p))
        {
            if (onEffects) onEffects (c.take.track);
            return;
        }

        if (! c.live && (menuBounds (r).expanded (4).contains (p) || e.mods.isPopupMenu()))
            showMenu (c.take.track);
    }

    void mouseDrag (const juce::MouseEvent& e) override { if (dragging >= 0) dragVolume (e); }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging >= 0 && onVolumeDone) onVolumeDone();
        dragging = -1;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto i = cardAt (e.getPosition());

        if (i >= 0 && ! cards[(size_t) i].live && nameBounds (cardBounds (i)).contains (e.getPosition()) && onRename)
            onRename (cards[(size_t) i].take.track);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jlimit (0, maxScroll(), scroll - juce::roundToInt (w.deltaY * 200.0f));
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        auto i = cardAt (e.getPosition());
        auto hot = i >= 0 && [&]
        {
            auto r = cardBounds (i);
            auto p = e.getPosition();
            return sliderBounds (r).expanded (0, 6).contains (p) || switchBounds (r).contains (p) || effectsBounds (r).contains (p) || fxSwitchBounds (r).contains (p)
                   || (! cards[(size_t) i].live && menuBounds (r).contains (p));
        }();
        setMouseCursor (hot ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    static constexpr float minDb = -30.0f, maxDb = 12.0f;

private:
    struct Card { Take take; int number; bool live; };
    static constexpr int cardHeight = 112, gap = 10;

    juce::Rectangle<int> listArea() const { return getLocalBounds().reduced (12, 14).withTrimmedTop (38); }
    juce::Rectangle<int> cardBounds (int i) const { return listArea().withHeight (cardHeight).translated (0, i * (cardHeight + gap) - scroll); }
    int maxScroll() const { return juce::jmax (0, (int) cards.size() * (cardHeight + gap) - gap - listArea().getHeight()); }

    // A card: the name row (dot, name, switch, menu), a line about it, then its level and Effects.
    static juce::Rectangle<int> inner (juce::Rectangle<int> r)         { return r.reduced (14, 12); }
    static juce::Rectangle<int> nameBounds (juce::Rectangle<int> r)    { return inner (r).removeFromTop (22).withTrimmedLeft (40).withTrimmedRight (80); }
    static juce::Rectangle<int> switchBounds (juce::Rectangle<int> r)  { return inner (r).removeFromTop (22).withTrimmedRight (30).removeFromRight (36).withSizeKeepingCentre (36, 20); }
    static juce::Rectangle<int> menuBounds (juce::Rectangle<int> r)    { return inner (r).removeFromTop (22).removeFromRight (24); }
    static juce::Rectangle<int> controlsRow (juce::Rectangle<int> r)   { return inner (r).withTrimmedTop (48).removeFromTop (28); }
    static juce::Rectangle<int> effectsBounds (juce::Rectangle<int> r) { return controlsRow (r).removeFromRight (92); }
    static juce::Rectangle<int> fxSwitchBounds (juce::Rectangle<int> r) { return controlsRow (r).withTrimmedRight (98).removeFromRight (30).withSizeKeepingCentre (30, 18); }
    static juce::Rectangle<int> sliderBounds (juce::Rectangle<int> r)  { return controlsRow (r).withTrimmedLeft (24).withTrimmedRight (92 + 42 + 40).withSizeKeepingCentre (controlsRow (r).getWidth() - 24 - 174, 14); }

    int cardAt (juce::Point<int> p) const
    {
        if (! listArea().contains (p))
            return -1;

        for (int i = 0; i < (int) cards.size(); ++i)
            if (cardBounds (i).contains (p))
                return i;

        return -1;
    }

    void dragVolume (const juce::MouseEvent& e)
    {
        for (int i = 0; i < (int) cards.size(); ++i)
            if (cards[(size_t) i].take.track == dragging)
            {
                auto s = sliderBounds (cardBounds (i)).toFloat();
                auto proportion = juce::jlimit (0.0f, 1.0f, ((float) e.x - s.getX()) / s.getWidth());
                auto db = minDb + proportion * (maxDb - minDb);
                if (std::abs (db) < 0.6f) db = 0.0f;   // a little catch at 0 dB
                if (onVolume) onVolume (dragging, db);
            }
    }

    static juce::String clock (double s)
    {
        auto n = juce::roundToInt (juce::jmax (0.0, s));
        return juce::String (n / 60) + ":" + juce::String (n % 60).paddedLeft ('0', 2);
    }

    void paintCard (juce::Graphics& g, const Card& c, juce::Rectangle<int> r)
    {
        auto& t = c.take;
        auto colour = colourFor (c.number);
        auto recordingNow = c.live && state.recording;
        auto box = r.toFloat().reduced (0.75f);
        auto lit = c.live ? state.hearing || recordingNow : t.on;

        // Live: an outline until it's recorded. Recording: solid red. Recorded: a solid card.
        if (recordingNow)
        {
            g.setColour (colours::record.withAlpha (0.16f));
            g.fillRoundedRectangle (box, 16.0f);
            g.setColour (colours::record);
            g.drawRoundedRectangle (box, 16.0f, 1.8f);
        }
        else if (c.live)
        {
            juce::Path outline, dashed;
            outline.addRoundedRectangle (box, 16.0f);
            const float dashes[] = { 6.0f, 5.0f };
            juce::PathStrokeType (1.4f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (colours::accent.withAlpha (0.06f));
            g.fillPath (outline);
            g.setColour (colours::accent.withAlpha (0.75f));
            g.fillPath (dashed);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRoundedRectangle (box, 16.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (box, 16.0f, 1.0f);
        }

        auto in = inner (r);
        auto top = in.removeFromTop (22);

        // Dot: its number (recorded), or a mic (live).
        auto dot = top.removeFromLeft (28).withSizeKeepingCentre (26, 26).toFloat();
        if (c.live)
        {
            g.setColour (recordingNow ? colours::record : colours::accent.withAlpha (lit ? 1.0f : 0.35f));
            g.fillEllipse (dot);
            stage::drawIcon (g, "mic", dot.reduced (6.0f), juce::Colours::white);
        }
        else
        {
            g.setColour (t.on ? colour : colour.withAlpha (0.3f));
            g.fillEllipse (dot);
            g.setColour (juce::Colours::white);
            g.setFont (fonts::ui (12.5f, fonts::Weight::bold));
            g.drawText (juce::String (c.number), dot, juce::Justification::centred);
        }

        top.removeFromLeft (12);
        g.setColour (lit ? colours::text : colours::dim);
        g.setFont (fonts::ui (14.5f, fonts::Weight::semibold));
        g.drawText (c.live ? (recordingNow ? t.name : juce::String ("Your voice")) : t.name, top.withTrimmedRight (80), juce::Justification::centredLeft, true);

        // The switch: Hear yourself on the live card, playback on a take.
        auto sw = switchBounds (r).toFloat();
        auto swOn = c.live ? state.hearing : t.on;
        auto swColour = c.live ? colours::accent : colour;
        g.setColour (swOn ? swColour : juce::Colours::white.withAlpha (0.14f));
        g.fillRoundedRectangle (sw, sw.getHeight() / 2.0f);
        g.setColour (juce::Colours::white);
        auto knob = sw.reduced (3.0f).withWidth (sw.getHeight() - 6.0f);
        g.fillEllipse (swOn ? knob.withX (sw.getRight() - 3.0f - knob.getWidth()) : knob);

        if (c.live)
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (10.5f, fonts::Weight::semibold));
            g.drawText ("HEAR", menuBounds (r).withWidth (34).translated (-4, 0), juce::Justification::centredRight);
        }
        else
        {
            auto m = menuBounds (r).toFloat();
            g.setColour (colours::dim);
            for (int d = -1; d <= 1; ++d)
                g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre (m.getCentre().translated ((float) d * 6.0f, 0.0f)));
        }

        // A line about it.
        in.removeFromTop (4);
        auto line = in.removeFromTop (18).withTrimmedLeft (40);
        juce::String text;
        auto lineColour = colours::dim;

        if (recordingNow)    { text = "Recording  " + clock (state.recordedSeconds); lineColour = colours::record; }
        else if (c.live)     text = (state.hearing ? juce::String ("Live as you hear it") : juce::String ("Hear yourself is off")) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 next: ")) + t.name;
        else                 text = clock (t.end - t.start) + " sung, from " + clock (t.start) + (t.on ? juce::String() : juce::String ("  (off)"));

        g.setColour (lineColour);
        g.setFont (fonts::ui (12.0f));
        g.drawText (text, line, juce::Justification::centredLeft, true);

        // Its level.
        auto row = controlsRow (r);
        stage::drawIcon (g, "headphones", row.removeFromLeft (18).withSizeKeepingCentre (14, 14).toFloat(), colours::dim);
        auto s = sliderBounds (r).toFloat();
        auto track = s.withSizeKeepingCentre (s.getWidth(), 4.0f);
        auto proportion = (juce::jlimit (minDb, maxDb, t.volumeDb) - minDb) / (maxDb - minDb);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (c.live ? colours::accent : colour);
        g.fillRoundedRectangle (track.withWidth (track.getWidth() * proportion), 2.0f);
        auto zero = track.getX() + track.getWidth() * (-minDb / (maxDb - minDb));
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (1.0f, 8.0f).withCentre ({ zero, track.getCentreY() }));
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre ({ track.getX() + track.getWidth() * proportion, track.getCentreY() }));

        g.setColour (colours::dim);
        g.setFont (fonts::ui (11.0f));
        auto db = juce::roundToInt (t.volumeDb);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db) + " dB", s.withX (s.getRight() + 2.0f).withWidth (40.0f).toNearestInt(), juce::Justification::centredLeft);

        // Its effects: switched on or off, and the button that opens them.
        {
            auto sw2 = fxSwitchBounds (r).toFloat();
            g.setColour (t.effectsOn ? (c.live ? colours::accent : colour) : juce::Colours::white.withAlpha (0.14f));
            g.fillRoundedRectangle (sw2, sw2.getHeight() / 2.0f);
            g.setColour (juce::Colours::white);
            auto k = sw2.reduced (3.0f).withWidth (sw2.getHeight() - 6.0f);
            g.fillEllipse (t.effectsOn ? k.withX (sw2.getRight() - 3.0f - k.getWidth()) : k);
            g.setColour (colours::dim);
            g.setFont (fonts::ui (9.5f, fonts::Weight::semibold));
            g.drawText ("FX", sw2.withY (sw2.getY() - 12.0f).withHeight (10.0f), juce::Justification::centred);
        }

        auto fx = effectsBounds (r).toFloat().reduced (0.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillRoundedRectangle (fx, fx.getHeight() / 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (fx.reduced (0.5f), fx.getHeight() / 2.0f, 1.0f);
        stage::drawIcon (g, "sparkle", fx.removeFromLeft (30.0f).reduced (9.0f, 8.0f).translated (2.0f, 0.0f), colours::text);
        fx.removeFromLeft (4.0f);
        g.setColour (colours::text);
        g.setFont (fonts::ui (12.0f, fonts::Weight::semibold));
        g.drawText ("Effects " + juce::String (t.effects), fx.withTrimmedRight (10.0f), juce::Justification::centredLeft);

        // How much of the song a take covers.
        if (! c.live && t.recorded())
        {
            auto lane = juce::Rectangle<float> ((float) r.getX() + 14.0f, (float) r.getBottom() - 9.0f, (float) r.getWidth() - 28.0f, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (lane, 1.5f);
            auto x0 = lane.getX() + lane.getWidth() * (float) (t.start / state.songSeconds);
            auto x1 = lane.getX() + lane.getWidth() * (float) juce::jmin (1.0, t.end / state.songSeconds);
            g.setColour (t.on ? colour : colour.withAlpha (0.35f));
            g.fillRoundedRectangle ({ x0, lane.getY(), juce::jmax (3.0f, x1 - x0), lane.getHeight() }, 1.5f);
        }
    }

    void showMenu (int track)
    {
        juce::PopupMenu menu;
        menu.addItem ("Effects...", [this, track] { if (onEffects) onEffects (track); });
        menu.addItem ("Rename...", [this, track] { if (onRename) onRename (track); });
        menu.addItem ("Sound like the record", [this, track] { if (onMatch) onMatch (track); });
        menu.addSeparator();
        menu.addItem ("Delete take...", [this, track] { if (onDelete) onDelete (track); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    State state;
    std::vector<Card> cards;
    juce::String lastKey;
    int scroll = 0, dragging = -1;
};
}
