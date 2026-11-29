#pragma once

#include "Stage.h"
#include "karaoke/Takes.h"

namespace ts
{
/** The song's takes beside the lyrics: who sang, how much of the song, which ones play. Click a
    take to choose it (Sound like the record and the mic work on it), switch it on or off to hear
    it, double-click to rename, or use its menu. */
class TakesPanel : public juce::Component
{
public:
    std::function<void (int track)> onSelect, onRename, onDelete, onMatch;
    std::function<void (int track, bool on)> onSwitch;

    static juce::Colour colourFor (int index)
    {
        static const juce::Colour palette[] { colours::accent, colours::pink, juce::Colour (0xff2dd4bf), colours::amber, juce::Colour (0xff60a5fa) };
        return palette[index % 5];
    }

    /** The takes now; recordingTrack is the take being recorded (-1 when not), for recordedSeconds so far. */
    /** Returns true when anything shown changed. */
    bool set (std::vector<Take> t, int selectedTrack, int recordingTrack, double recordedSeconds, double songSeconds)
    {
        juce::String key;
        for (auto& x : t) key << x.track << x.name << x.start << x.end << (int) x.on << "|";
        key << selectedTrack << recordingTrack << (int) recordedSeconds << songSeconds;

        if (key == lastKey)
            return false;

        lastKey = key;
        takes = std::move (t);
        selected = selectedTrack;
        recording = recordingTrack;
        recorded = recordedSeconds;
        length = juce::jmax (1.0, songSeconds);
        scroll = juce::jlimit (0, maxScroll(), scroll);
        repaint();
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        stage::paintGlass (g, r, 20.0f);
        auto inner = getLocalBounds().reduced (16, 14);
        auto head = inner.removeFromTop (30);

        g.setColour (colours::text);
        g.setFont (fonts::ui (16.0f, fonts::Weight::bold));
        g.drawText ("Takes", head, juce::Justification::centredLeft);

        int recordedTakes = 0;
        for (auto& t : takes) recordedTakes += t.recorded() ? 1 : 0;

        auto count = juce::String (recordedTakes) + (recordedTakes == 1 ? " recording" : " recordings");
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.5f));
        g.drawText (count, head, juce::Justification::centredRight);
        inner.removeFromTop (8);

        if (recordedTakes == 0 && recording < 0)
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (13.5f));
            g.drawFittedText ("Nothing recorded yet.\n\nPress Record and sing: every recording is kept as a take of its own, "
                              "so someone else can sing the same song after you.",
                              inner.removeFromTop (120), juce::Justification::topLeft, 6);
            return;
        }

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (listArea());

        for (int i = 0; i < (int) takes.size(); ++i)
            paintRow (g, i, rowBounds (i));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto i = rowAt (e.getPosition());

        if (i < 0)
            return;

        auto& t = takes[(size_t) i];
        auto row = rowBounds (i);

        if (switchBounds (row).expanded (4).contains (e.getPosition()))
        {
            if (onSwitch) onSwitch (t.track, ! t.on);
            return;
        }

        if (menuBounds (row).expanded (4).contains (e.getPosition()))
        {
            showMenu (t.track);
            return;
        }

        if (e.mods.isPopupMenu()) { showMenu (t.track); return; }
        if (onSelect) onSelect (t.track);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto i = rowAt (e.getPosition()); i >= 0 && ! menuBounds (rowBounds (i)).contains (e.getPosition())
                                                    && ! switchBounds (rowBounds (i)).contains (e.getPosition()) && onRename)
            onRename (takes[(size_t) i].track);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jlimit (0, maxScroll(), scroll - juce::roundToInt (w.deltaY * 200.0f));
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (rowAt (e.getPosition()) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    static constexpr int rowHeight = 70, gap = 8;

    juce::Rectangle<int> listArea() const { return getLocalBounds().reduced (12, 14).withTrimmedTop (38); }
    juce::Rectangle<int> rowBounds (int i) const { return listArea().withHeight (rowHeight).translated (0, i * (rowHeight + gap) - scroll); }
    static juce::Rectangle<int> switchBounds (juce::Rectangle<int> row) { return row.reduced (12, 0).withTrimmedRight (28).removeFromRight (36).withSizeKeepingCentre (36, 20).translated (0, -6); }
    static juce::Rectangle<int> menuBounds (juce::Rectangle<int> row) { return row.reduced (8, 0).removeFromRight (24).withSizeKeepingCentre (24, 24).translated (0, -6); }
    int maxScroll() const { return juce::jmax (0, (int) takes.size() * (rowHeight + gap) - gap - listArea().getHeight()); }

    int rowAt (juce::Point<int> p) const
    {
        if (! listArea().contains (p))
            return -1;

        for (int i = 0; i < (int) takes.size(); ++i)
            if (rowBounds (i).contains (p))
                return i;

        return -1;
    }

    static juce::String clock (double s)
    {
        auto n = juce::roundToInt (juce::jmax (0.0, s));
        return juce::String (n / 60) + ":" + juce::String (n % 60).paddedLeft ('0', 2);
    }

    void paintRow (juce::Graphics& g, int i, juce::Rectangle<int> row)
    {
        auto& t = takes[(size_t) i];
        auto colour = colourFor (i);
        auto isSelected = t.track == selected, isRecording = t.track == recording;
        auto box = row.toFloat();

        g.setColour (juce::Colours::white.withAlpha (isSelected ? 0.09f : 0.04f));
        g.fillRoundedRectangle (box, 14.0f);
        g.setColour (isRecording ? colours::record : isSelected ? colour.withAlpha (0.9f) : juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (box.reduced (0.5f), 14.0f, isSelected || isRecording ? 1.5f : 1.0f);

        auto r = row.reduced (12, 10);
        auto bottom = r.removeFromBottom (4);
        r.removeFromBottom (6);

        // Its number in its colour (the same colour marks it on the timeline).
        auto dot = r.removeFromLeft (30).withSizeKeepingCentre (30, 30).toFloat();
        g.setColour (t.on || isRecording ? colour : colour.withAlpha (0.3f));
        g.fillEllipse (dot);
        g.setColour (juce::Colours::white);
        g.setFont (fonts::ui (13.0f, fonts::Weight::bold));
        g.drawText (juce::String (i + 1), dot, juce::Justification::centred);
        r.removeFromLeft (10);
        r.removeFromRight (72);   // the switch and the menu

        g.setColour (t.on || isRecording ? colours::text : colours::dim);
        g.setFont (fonts::ui (14.5f, fonts::Weight::semibold));
        g.drawText (t.name, r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);

        juce::String line;
        auto lineColour = colours::dim;

        if (isRecording)      { line = "Recording  " + clock (recorded); lineColour = colours::record; }
        else if (t.recorded()) line = clock (t.end - t.start) + " sung, from " + clock (t.start) + (t.on ? juce::String() : juce::String ("  (off)"));
        else                   line = "Nothing recorded yet";

        g.setColour (lineColour);
        g.setFont (fonts::ui (12.0f));
        g.drawText (line, r, juce::Justification::topLeft, true);

        // How much of the song it covers.
        auto lane = bottom.withTrimmedLeft (40).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRoundedRectangle (lane, 2.0f);

        if (t.recorded())
        {
            auto x0 = lane.getX() + lane.getWidth() * (float) (t.start / length);
            auto x1 = lane.getX() + lane.getWidth() * (float) juce::jmin (1.0, t.end / length);
            g.setColour (t.on ? colour : colour.withAlpha (0.35f));
            g.fillRoundedRectangle ({ x0, lane.getY(), juce::jmax (3.0f, x1 - x0), lane.getHeight() }, 2.0f);
        }

        // On or off for playback: a small switch.
        auto sw = switchBounds (row).toFloat();
        g.setColour (t.on ? colour : juce::Colours::white.withAlpha (0.14f));
        g.fillRoundedRectangle (sw, sw.getHeight() / 2.0f);
        g.setColour (juce::Colours::white);
        auto knob = sw.reduced (3.0f).withWidth (sw.getHeight() - 6.0f);
        g.fillEllipse (t.on ? knob.withX (sw.getRight() - 3.0f - knob.getWidth()) : knob);

        // Its menu.
        auto m = menuBounds (row).toFloat();
        g.setColour (colours::dim);
        for (int d = -1; d <= 1; ++d)
            g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre (m.getCentre().translated ((float) d * 6.0f, 0.0f)));
    }

    void showMenu (int track)
    {
        juce::PopupMenu menu;
        menu.addItem ("Rename...", [this, track] { if (onRename) onRename (track); });
        menu.addItem ("Sound like the record", [this, track] { if (onMatch) onMatch (track); });
        menu.addSeparator();
        menu.addItem ("Delete take...", [this, track] { if (onDelete) onDelete (track); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    std::vector<Take> takes;
    juce::String lastKey;
    int selected = -1, recording = -1, scroll = 0;
    double recorded = 0.0, length = 1.0;
};
}
