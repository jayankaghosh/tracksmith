#include "TunerView.h"

namespace ts
{
TunerView::TunerView (juce::AudioDeviceManager& dm, int deviceChannel, const juce::String& name)
    : tap (dm), inputName (name)
{
    tap.listenTo (deviceChannel);
    setSize (260, 190);
    startTimerHz (15);
}

void TunerView::timerCallback()
{
    auto n = tap.readLatest (buffer.data(), (int) buffer.size());
    auto r = detectPitch (buffer.data(), n, tap.getSampleRate());

    if (r.valid)
    {
        smoothedCents = reading.valid && reading.note == r.note ? smoothedCents * 0.6f + r.cents * 0.4f : r.cents;
        reading = r;
        framesSinceNote = 0;
    }
    else if (++framesSinceNote > 15) // keep the last note on screen for a second
    {
        reading = {};
    }

    repaint();
}

void TunerView::paint (juce::Graphics& g)
{
    g.fillAll (colours::raised);
    auto r = getLocalBounds().reduced (16, 12);

    g.setColour (colours::faint);
    g.setFont (fonts::caps());
    g.drawText ("TUNER  /  " + inputName.toUpperCase(), r.removeFromTop (14), juce::Justification::centredLeft, true);

    auto inTune = reading.valid && std::abs (smoothedCents) < 5.0f;
    auto noteColour = ! reading.valid ? colours::faint : inTune ? colours::ok : colours::text;

    auto noteArea = r.removeFromTop (70);
    g.setColour (noteColour);
    g.setFont (fonts::ui (52.0f, fonts::Weight::bold));
    g.drawText (reading.valid ? reading.note : juce::String ("-"), noteArea, juce::Justification::centred);

    if (reading.valid)
    {
        g.setFont (fonts::mono (13.0f));
        g.setColour (colours::dim);
        g.drawText (juce::String (reading.octave), noteArea.withTrimmedLeft (noteArea.getWidth() / 2 + 30).withTrimmedTop (30),
                    juce::Justification::topLeft);
    }

    // Cents scale: -50 .. +50, with a green zone in the middle
    auto scale = r.removeFromTop (34).reduced (6, 8).toFloat();
    g.setColour (colours::well);
    g.fillRoundedRectangle (scale, 4.0f);
    g.setColour (colours::ok.withAlpha (0.25f));
    g.fillRoundedRectangle (scale.withSizeKeepingCentre (scale.getWidth() * 0.1f, scale.getHeight()), 3.0f);

    for (int c = -50; c <= 50; c += 10)
    {
        auto x = scale.getX() + scale.getWidth() * (c + 50) / 100.0f;
        g.setColour (c == 0 ? colours::dim : colours::line2);
        g.fillRect (x - 0.5f, scale.getY() + (c == 0 ? 0.0f : 5.0f), 1.0f, scale.getHeight() - (c == 0 ? 0.0f : 10.0f));
    }

    if (reading.valid)
    {
        auto x = scale.getX() + scale.getWidth() * (juce::jlimit (-50.0f, 50.0f, smoothedCents) + 50.0f) / 100.0f;
        g.setColour (inTune ? colours::ok : colours::pink);
        g.fillRoundedRectangle (x - 2.0f, scale.getY() - 4.0f, 4.0f, scale.getHeight() + 8.0f, 2.0f);
    }

    g.setFont (fonts::mono (11.0f, fonts::Weight::medium));
    g.setColour (colours::dim);
    auto bottom = r.removeFromTop (22);
    g.drawText (reading.valid ? juce::String (reading.hz, 1) + " Hz" : juce::String ("Play a single note"), bottom, juce::Justification::centredLeft);

    if (reading.valid)
        g.drawText ((smoothedCents >= 0 ? "+" : "") + juce::String (juce::roundToInt (smoothedCents)) + " cents", bottom,
                    juce::Justification::centredRight);
}
}
