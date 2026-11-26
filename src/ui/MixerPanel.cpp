#include "MixerPanel.h"

namespace ts
{
namespace
{
    constexpr int stripWidth = 92, masterWidth = 120, gap = 6;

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

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (isMaster() ? colours::line2 : colours::line);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);

        auto inner = getLocalBounds().reduced (7);
        auto title = inner.removeFromTop (16);
        auto colour = isMaster() ? juce::Colours::white : bus() >= 0 ? colours::accent
                    : (session.track (index) != nullptr ? session.track (index)->getColour() : colours::dim);
        g.setColour (colour);
        g.fillRoundedRectangle (title.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat(), 2.0f);
        title.removeFromLeft (6);
        g.setColour (colours::text);
        g.setFont (fonts::ui (11.0f, fonts::Weight::semibold));
        g.drawText (isMaster() ? juce::String ("Master") : bus() == 0 ? juce::String ("Reverb") : bus() == 1 ? juce::String ("Delay")
                    : (session.track (index) != nullptr ? session.track (index)->getName() : juce::String()),
                    title, juce::Justification::centredLeft, true);

        // "Pan" caption beside the knob
        g.setColour (colours::faint);
        g.setFont (fonts::ui (9.5f));
        g.drawText ("Pan", panRow.withWidth (24), juce::Justification::centredLeft);

        if (isTrack())
        {
            g.drawText ("Rv", sendRow.withWidth (16), juce::Justification::centredLeft);
            g.drawText ("Dl", sendRow.withTrimmedLeft (sendRow.getWidth() / 2 + 2).withWidth (16), juce::Justification::centredLeft);
        }

        // dB scale beside the fader
        g.setFont (fonts::mono (8.5f, fonts::Weight::medium));

        for (auto db : { 6.0, 0.0, -6.0, -12.0, -24.0, -48.0 })
        {
            auto y = fader.getY() + fader.getHeight() - 6 - (int) ((fader.getHeight() - 12) * faderPosFromDb (db));
            g.drawText (db > 0 ? "+" + juce::String ((int) db) : juce::String ((int) db),
                        scaleArea.withY (y - 5).withHeight (10), juce::Justification::centredRight);
        }

        g.setColour (colours::dim);
        g.setFont (fonts::mono (10.0f));
        g.drawText (dbText (dbFromFaderPos (fader.getValue())), footer, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto inner = getLocalBounds().reduced (7);
        inner.removeFromTop (20);
        panRow = inner.removeFromTop (24);
        pan.setBounds (panRow.withTrimmedLeft (26).removeFromLeft (24));

        if (isTrack())
        {
            sendRow = inner.removeFromTop (22);
            auto half = sendRow.getWidth() / 2;
            sends[0].setBounds (sendRow.getX() + 14, sendRow.getY() + 1, 20, 20);
            sends[1].setBounds (sendRow.getX() + half + 16, sendRow.getY() + 1, 20, 20);
        }
        inner.removeFromTop (4);
        footer = inner.removeFromBottom (18);

        if (isTrack())
            arm.setBounds (footer.removeFromRight (20).withSizeKeepingCentre (20, 16));

        meter.setBounds (inner.removeFromRight (18).reduced (0, 4));
        inner.removeFromRight (2);
        scaleArea = inner.removeFromLeft (20);
        fader.setBounds (inner);
    }

private:
    Session& session;
    const int index;
    juce::Slider pan, fader;
    LevelMeter meter { LevelMeter::Orientation::vertical, 2 };
    Toggle arm { "R", colours::record };
    juce::Rectangle<int> panRow, sendRow, scaleArea, footer;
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
