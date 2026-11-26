#include "AudioSettingsPanel.h"
#include "core/Format.h"
#include "Theme.h"

namespace ts
{
AudioSettingsPanel::AudioSettingsPanel (te::Engine& e)
    : engine (e),
      selector (e.getDeviceManager().deviceManager,
                0, 256,   // inputs
                0, 256,   // outputs
                false, false, false, false)
{
    addAndMakeVisible (selector);
    addAndMakeVisible (latencyLabel);
    addAndMakeVisible (measureButton);

    // Recording offset: typed by the user or set by measuring.
    for (auto* l : { &offsetCaption, &offsetValue, &offsetUnit })
        addAndMakeVisible (l);

    offsetCaption.setText ("Recording offset", juce::dontSendNotification);
    offsetCaption.setTooltip ("Extra correction for every new recording, on top of what the interface reports. "
                              "Positive moves takes earlier. Measure it, or type it yourself.");
    offsetUnit.setText ("ms earlier", juce::dontSendNotification);
    offsetValue.setEditable (true, true);
    offsetValue.setJustificationType (juce::Justification::centredRight);
    offsetValue.setColour (juce::Label::backgroundColourId, colours::well);
    offsetValue.setColour (juce::Label::outlineColourId, colours::line);
    offsetValue.setFont (fonts::mono (13.0f));
    offsetValue.onTextChange = [this]
    {
        if (setOffsetMs)
            setOffsetMs (offsetValue.getText().retainCharacters ("-0123456789.").getDoubleValue());

        if (getOffsetMs)
            offsetValue.setText (juce::String (getOffsetMs(), 1), juce::dontSendNotification);
    };
    measureButton.setTooltip ("Measure the real round trip with a loopback cable or headphones against a mic");
    measureButton.onClick = [this] { if (onMeasureLatency) onMeasureLatency(); };
    latencyLabel.setJustificationType (juce::Justification::centredLeft);
    latencyLabel.setFont (fonts::ui (14.0f, fonts::Weight::semibold));

    engine.getDeviceManager().deviceManager.addChangeListener (this);
    updateLatency();
    setSize (560, 560);
}

AudioSettingsPanel::~AudioSettingsPanel()
{
    engine.getDeviceManager().deviceManager.removeChangeListener (this);
}

void AudioSettingsPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto offsetRow = r.removeFromBottom (28);
    offsetCaption.setBounds (offsetRow.removeFromLeft (140));
    offsetValue.setBounds (offsetRow.removeFromLeft (70).reduced (0, 2));
    offsetRow.removeFromLeft (6);
    offsetUnit.setBounds (offsetRow);
    r.removeFromBottom (4);
    auto bottom = r.removeFromBottom (30);
    measureButton.setBounds (bottom.removeFromRight (150));
    latencyLabel.setBounds (bottom);
    selector.setBounds (r);
}

void AudioSettingsPanel::visibilityChanged()
{
    if (getOffsetMs)
        offsetValue.setText (juce::String (getOffsetMs(), 1), juce::dontSendNotification);
}

void AudioSettingsPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateLatency();
}

void AudioSettingsPanel::updateLatency()
{
    if (auto* device = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
    {
        auto samples = roundTripLatencySamples (device->getInputLatencyInSamples(), device->getOutputLatencyInSamples(),
                                                device->getCurrentBufferSizeSamples());
        latencyLabel.setText ("Round-trip latency: " + formatLatency (samples, device->getCurrentSampleRate()),
                              juce::dontSendNotification);
    }
    else
    {
        latencyLabel.setText ("No audio device", juce::dontSendNotification);
    }
}
}
