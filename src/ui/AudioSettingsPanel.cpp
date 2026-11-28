#include "AudioSettingsPanel.h"
#include "core/Format.h"
#include "core/InputLevel.h"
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

    // The level macOS gives the input before any app hears it. Too high and loud singing clips (crackles),
    // which nothing after it can undo.
    for (auto* c : { (juce::Component*) &micCaption, (juce::Component*) &micLevel, (juce::Component*) &micNote })
        addAndMakeVisible (c);

    micCaption.setText ("Mic level", juce::dontSendNotification);
    micCaption.setTooltip ("How loud your input reaches Tracksmith. If takes crackle on loud notes, turn it down.");
    micLevel.setRange (0.0, 100.0, 1.0);
    micLevel.setTextValueSuffix (" %");
    micLevel.onValueChange = [this]
    {
        if (micDevice.isNotEmpty())
            setDeviceInputVolume (micDevice, (float) micLevel.getValue() / 100.0f);
    };
    micNote.setFont (fonts::ui (12.0f));
    micNote.setColour (juce::Label::textColourId, colours::textDim);

    engine.getDeviceManager().deviceManager.addChangeListener (this);
    updateLatency();
    updateMicLevel();
    setSize (560, 600);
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
    micNote.setBounds (r.removeFromBottom (18).withTrimmedLeft (140));
    auto micRow = r.removeFromBottom (28);
    micCaption.setBounds (micRow.removeFromLeft (140));
    micLevel.setBounds (micRow);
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
    updateMicLevel();
}

void AudioSettingsPanel::updateMicLevel()
{
    auto& dm = engine.getDeviceManager().deviceManager;
    micDevice = dm.getCurrentAudioDevice() != nullptr ? dm.getAudioDeviceSetup().inputDeviceName : juce::String();
    auto level = micDevice.isNotEmpty() ? deviceInputVolume (micDevice) : std::nullopt;

    micLevel.setEnabled (level.has_value());
    micLevel.setValue (level.has_value() ? *level * 100.0f : 0.0, juce::dontSendNotification);
    micNote.setText (level.has_value() ? "Loud notes crackling? Turn this down a little and record again."
                                       : (micDevice.isEmpty() ? juce::String ("No input selected.")
                                                              : "Use the gain knob on your interface to set this input's level."),
                     juce::dontSendNotification);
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
