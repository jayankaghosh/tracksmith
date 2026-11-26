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
    latencyLabel.setJustificationType (juce::Justification::centredLeft);
    latencyLabel.setFont (fonts::ui (14.0f, fonts::Weight::semibold));

    engine.getDeviceManager().deviceManager.addChangeListener (this);
    updateLatency();
    setSize (560, 520);
}

AudioSettingsPanel::~AudioSettingsPanel()
{
    engine.getDeviceManager().deviceManager.removeChangeListener (this);
}

void AudioSettingsPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    latencyLabel.setBounds (r.removeFromBottom (28));
    selector.setBounds (r);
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
