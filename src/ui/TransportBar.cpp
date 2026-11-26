#include "TransportBar.h"
#include "Theme.h"
#include "core/Format.h"

namespace ts
{
TransportBar::TransportBar (Session& s) : session (s)
{
    for (auto* b : { &toStartButton, &playButton, &stopButton, &recordButton, &settingsButton })
        addAndMakeVisible (b);

    toStartButton.setTooltip ("Return to start (Home)");
    playButton.setTooltip ("Play / pause (Space)");
    recordButton.setTooltip ("Record on armed tracks (R)");

    toStartButton.onClick = [this] { session.setPosition (te::TimePosition()); };
    playButton.onClick    = [this] { session.togglePlay(); };
    stopButton.onClick    = [this] { session.stop(); session.setPosition (te::TimePosition()); };
    recordButton.onClick  = [this] { if (onRecordPressed) onRecordPressed(); };
    settingsButton.onClick = [this] { if (onSettingsPressed) onSettingsPressed(); };

    for (auto* l : { &barsLabel, &clockLabel, &tempoLabel, &songLabel })
    {
        addAndMakeVisible (l);
        l->setJustificationType (juce::Justification::centred);
    }

    barsLabel.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    clockLabel.setFont (juce::FontOptions (14.0f));
    clockLabel.setColour (juce::Label::textColourId, colours::textDim);
    tempoLabel.setFont (juce::FontOptions (15.0f));
    songLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    songLabel.setJustificationType (juce::Justification::centredRight);

    startTimerHz (30);
    timerCallback();
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (10, 8);

    for (auto* b : { &toStartButton, &playButton, &stopButton, &recordButton })
    {
        b->setBounds (r.removeFromLeft (b == &toStartButton ? 40 : 64));
        r.removeFromLeft (6);
    }

    r.removeFromLeft (14);
    auto readout = r.removeFromLeft (150);
    barsLabel.setBounds (readout.removeFromTop (readout.getHeight() * 3 / 5));
    clockLabel.setBounds (readout);
    tempoLabel.setBounds (r.removeFromLeft (110));

    settingsButton.setBounds (r.removeFromRight (130));
    r.removeFromRight (12);
    songLabel.setBounds (r);
}

void TransportBar::timerCallback()
{
    auto& edit = session.edit();
    auto pos = session.position();
    auto bpm = edit.tempoSequence.getBpmAt (pos);
    auto beatsPerBar = edit.tempoSequence.getTimeSigAt (pos).numerator.get();

    barsLabel.setText (formatBarsBeats (pos, bpm, beatsPerBar), juce::dontSendNotification);
    clockLabel.setText (formatClock (pos), juce::dontSendNotification);
    tempoLabel.setText (juce::String (bpm, 1) + " BPM  " + juce::String (beatsPerBar) + "/"
                            + juce::String (edit.tempoSequence.getTimeSigAt (pos).denominator.get()),
                        juce::dontSendNotification);
    songLabel.setText (session.folder().name() + (session.hasUnsavedChanges() ? "  *" : ""),
                       juce::dontSendNotification);

    playButton.setButtonText (session.isPlaying() ? "Pause" : "Play");
    recordButton.setColour (juce::TextButton::buttonColourId,
                            session.isRecording() ? colours::record : colours::panelLight);
}
}
