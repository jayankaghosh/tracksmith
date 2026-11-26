#include "MixerPanel.h"

namespace ts
{
namespace
{
    constexpr int stripWidth = 104, masterWidth = 168, gap = 8;

    /** Fader travel: dB to 0..1 so 0 dB sits a bit below the top, like a console. */
    double faderPosFromDb (double db)  { return db <= -60.0 ? 0.0 : std::pow ((db + 60.0) / 66.0, 2.2); }
    double dbFromFaderPos (double p)   { return p <= 0.0 ? -60.0 : 66.0 * std::pow (p, 1.0 / 2.2) - 60.0; }

    juce::String dbText (double db)
    {
        if (db <= -59.9) return juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e dB"));
        auto rounded = std::round (db * 10.0) / 10.0;
        return (rounded > 0.0 ? "+" : "") + juce::String (rounded == 0.0 ? 0.0 : rounded, 1) + " dB";
    }
}

class MixerPanel::Strip : public juce::Component
{
public:
    Strip (Session& s, int trackIndex) : session (s), index (trackIndex)
    {
        auto* vp = volumePlugin();

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip ("Pan (double-click to centre)");
        pan.getProperties().set ("bipolar", true);
        pan.setValue (vp != nullptr ? vp->getPan() : 0.0, juce::dontSendNotification);
        pan.onValueChange = [this] { if (auto* v = volumePlugin()) v->setPan ((float) pan.getValue()); };

        if (isTrack())
        {
            for (int bus = 0; bus < 2; ++bus)
            {
                auto& k = sends[(size_t) bus];
                k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                k.setRange (-60.0, 6.0, 0.1);
                k.setDoubleClickReturnValue (true, -60.0);
                k.setTooltip (bus == 0 ? "Reverb send (double-click for off)" : "Delay send (double-click for off)");
                k.getProperties().set ("arcColour", (juce::int64) (bus == 0 ? colours::teal : colours::amber).getARGB());
                k.setValue (juce::jmax (-60.0f, session.sendLevel (index, bus)), juce::dontSendNotification);
                k.onValueChange = [this, bus]
                {
                    auto v = (float) sends[(size_t) bus].getValue();
                    session.setSendLevel (index, bus, v <= -59.9f ? -100.0f : v);
                };
                addAndMakeVisible (k);
            }
        }
        addAndMakeVisible (pan);

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (0.0, 1.0, 0.0);
        fader.setDoubleClickReturnValue (true, faderPosFromDb (0.0));
        fader.setTooltip ("Volume (double-click for 0 dB)");
        fader.setValue (faderPosFromDb (vp != nullptr ? vp->getVolumeDb() : 0.0), juce::dontSendNotification);
        fader.onValueChange = [this]
        {
            if (auto* v = volumePlugin())
                v->setVolumeDb ((float) dbFromFaderPos (fader.getValue()));
            repaint();
        };
        addAndMakeVisible (fader);
        addAndMakeVisible (meter);

        if (isMaster())
        {
            if (auto* lm = session.masterMeter())
                meter.attach (&lm->measurer, lm);
        }
        else
        {
            if (auto* t = audioTrack())
                if (auto* lm = t->getLevelMeterPlugin())
                    meter.attach (&lm->measurer, lm);
        }

        if (isTrack())
        {
            arm.onClick = [this]
            {
                if (session.trackInput (index).isNotEmpty())
                    session.setArmed (index, ! session.isArmed (index));
                refresh();
            };
            arm.setTooltip ("Arm for recording");
            addAndMakeVisible (arm);
        }

        refresh();
    }

    bool isMaster() const { return index == -1; }
    bool isTrack() const  { return index >= 0; }
    int bus() const       { return index <= -2 ? -2 - index : -1; }

    te::AudioTrack* audioTrack() const
    {
        if (isTrack()) return session.track (index);
        if (bus() >= 0) return session.returnTrack (bus());
        return nullptr;
    }

    te::VolumeAndPanPlugin* volumePlugin() const
    {
        if (isMaster())
            return session.edit().getMasterVolumePlugin().get();

        if (auto* t = audioTrack())
            return t->getVolumePlugin();

        return nullptr;
    }

    void refresh()
    {
        if (isTrack())
        {
            arm.setToggleState (session.isArmed (index), juce::dontSendNotification);
            arm.setEnabled (! session.isRecording());

            for (int b = 0; b < 2; ++b)
                if (! sends[(size_t) b].isMouseButtonDown())
                    sends[(size_t) b].setValue (juce::jmax (-60.0f, session.sendLevel (index, b)), juce::dontSendNotification);
        }

        if (auto* v = volumePlugin(); v != nullptr && ! fader.isMouseButtonDown())
            fader.setValue (faderPosFromDb (v->getVolumeDb()), juce::dontSendNotification);

        updateReadouts();

        repaint();
    }

    juce::Colour stripColour() const
    {
        if (isMaster()) return colours::accent;
        if (bus() >= 0) return colours::line2.brighter (0.2f);
        return session.track (index) != nullptr ? session.track (index)->getColour() : colours::dim;
    }

    juce::String stripName() const
    {
        if (isMaster()) return "Master";
        if (bus() == 0) return "Reverb";
        if (bus() == 1) return "Delay";
        return session.track (index) != nullptr ? session.track (index)->getName() : juce::String();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        constexpr float radius = 8.0f;
        g.setColour (colours::raised);
        g.fillRoundedRectangle (r, radius);

        // Colour cap along the top edge
        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path outline;
            outline.addRoundedRectangle (r, radius);
            g.reduceClipRegion (outline);
            g.setColour (stripColour());
            g.fillRect (r.withHeight (3.0f));
        }

        g.setColour (isMaster() ? colours::accent.withAlpha (0.45f) : colours::line);
        g.drawRoundedRectangle (r, radius, 1.0f);

        g.setColour (colours::text);
        g.setFont (fonts::ui (12.0f, fonts::Weight::semibold));
        g.drawText (stripName(), titleRow, juce::Justification::centredLeft, true);

        // Caps labels under the knobs
        g.setColour (colours::faint);
        g.setFont (fonts::caps (8.0f));
        auto label = [&] (juce::Slider& k, const char* text)
        {
            g.drawText (text, k.getBounds().withY (k.getBottom() + 1).withHeight (11).expanded (8, 0), juce::Justification::centredTop);
        };
        label (pan, "PAN");

        if (isTrack())
        {
            label (sends[0], "REV");
            label (sends[1], "DLY");
        }

        if (isMaster())
        {
            auto info = readoutArea;
            g.setColour (colours::text);
            g.setFont (fonts::mono (20.0f));
            g.drawText (lufsText, info.removeFromTop (24), juce::Justification::bottomLeft);
            g.setColour (colours::faint);
            g.setFont (fonts::caps (8.0f));
            g.drawText ("LUFS  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  PEAK " + peakText,
                        info.removeFromTop (14), juce::Justification::centredLeft);
        }

        // dB scale beside the fader
        g.setFont (fonts::mono (8.5f, fonts::Weight::medium));
        g.setColour (colours::faint);

        for (auto db : { 6.0, 0.0, -6.0, -12.0, -24.0, -48.0 })
        {
            auto y = fader.getY() + fader.getHeight() - 6 - (int) ((fader.getHeight() - 12) * faderPosFromDb (db));
            g.drawText (db > 0 ? "+" + juce::String ((int) db) : juce::String ((int) db),
                        scaleArea.withY (y - 5).withHeight (10), juce::Justification::centredLeft);
        }

        auto db = dbFromFaderPos (fader.getValue());
        g.setColour (colours::dim);
        g.setFont (fonts::mono (11.0f, fonts::Weight::medium));
        g.drawText (dbText (db).upToLastOccurrenceOf (" dB", false, false), footer, juce::Justification::centredLeft);
        g.setColour (colours::faint);
        g.setFont (fonts::mono (10.0f, fonts::Weight::medium));
        g.drawText ("dB", footer, juce::Justification::centredRight);
    }

    void resized() override
    {
        auto inner = getLocalBounds().reduced (10, 8).withTrimmedTop (3);
        titleRow = inner.removeFromTop (20);

        if (isTrack())
            arm.setBounds (titleRow.removeFromRight (18).withSizeKeepingCentre (18, 18));

        inner.removeFromTop (6);
        auto knobs = inner.removeFromTop (26);
        constexpr int knob = 26, spacing = 3;
        pan.setBounds (knobs.removeFromLeft (knob));

        if (isTrack())
        {
            knobs.removeFromLeft (spacing);
            sends[0].setBounds (knobs.removeFromLeft (knob));
            knobs.removeFromLeft (spacing);
            sends[1].setBounds (knobs.removeFromLeft (knob));
        }

        if (isMaster())
            readoutArea = knobs.withTrimmedLeft (14).withY (knobs.getY() - 4).withHeight (40);

        inner.removeFromTop (18);
        footer = inner.removeFromBottom (16);
        inner.removeFromBottom (4);

        meter.setBounds (inner.removeFromRight (isMaster() ? 16 : 13).reduced (0, 4));
        inner.removeFromRight (4);
        scaleArea = inner.removeFromLeft (20);
        fader.setBounds (inner);
    }

    void updateReadouts()
    {
        if (! isMaster())
            return;

        auto l = session.loudness();
        auto dash = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
        lufsText = std::isfinite (l.shortTerm) && l.shortTerm > -70.0 ? juce::String (l.shortTerm, 1) : dash;
        auto peak = meter.getHeldPeakDb();
        peakText = peak > -99.0f ? juce::String (peak, 1) : dash;
    }

private:
    Session& session;
    const int index;
    juce::Slider pan, fader;
    LevelMeter meter { LevelMeter::Orientation::vertical, 2 };
    Toggle arm { "R", colours::record };
    juce::Rectangle<int> titleRow, scaleArea, footer, readoutArea;
    juce::String lufsText, peakText;
    std::array<juce::Slider, 2> sends;
};

//==============================================================================
MixerPanel::MixerPanel (Session& s) : session (s)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (8);

    master = std::make_unique<Strip> (session, -1);
    addAndMakeVisible (*master);

    rebuild();
    startTimerHz (5);
}

MixerPanel::~MixerPanel()
{
    viewport.setViewedComponent (nullptr, false);
}

void MixerPanel::rebuild()
{
    strips.clear();

    for (int i = 0; i < session.numTracks(); ++i)
        stripHolder.addAndMakeVisible (strips.add (new Strip (session, i)));

    returns.clear();

    for (int b = 0; b < 2; ++b)
        if (session.returnTrack (b) != nullptr)
            addAndMakeVisible (returns.add (new Strip (session, -2 - b)));

    resized();
}

void MixerPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::line);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    if (strips.isEmpty())
    {
        g.setColour (colours::faint);
        g.setFont (fonts::ui (12.0f));
        g.drawText ("Each track gets a channel strip here.", viewport.getBounds(), juce::Justification::centred);
    }
}

void MixerPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 10).withTrimmedTop (1);
    master->setBounds (r.removeFromRight (masterWidth));
    r.removeFromRight (gap);

    for (int i = returns.size(); --i >= 0;)
    {
        returns[i]->setBounds (r.removeFromRight (stripWidth));
        r.removeFromRight (gap);
    }

    viewport.setBounds (r);

    auto h = r.getHeight() - (strips.size() * (stripWidth + gap) > r.getWidth() ? 10 : 0);
    stripHolder.setSize (juce::jmax (r.getWidth(), strips.size() * (stripWidth + gap)), h);

    for (int i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (i * (stripWidth + gap), 0, stripWidth, h);
}

void MixerPanel::timerCallback()
{
    auto returnsNow = (session.returnTrack (0) != nullptr ? 1 : 0) + (session.returnTrack (1) != nullptr ? 1 : 0);

    if (strips.size() != session.numTracks() || returns.size() != returnsNow)
        rebuild();

    for (auto* s : strips)
        s->refresh();

    for (auto* s : returns)
        s->refresh();

    master->refresh();
}
}
