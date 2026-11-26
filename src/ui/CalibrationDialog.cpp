#include "CalibrationDialog.h"
#include "core/Format.h"

namespace ts
{
CalibrationDialog::CalibrationDialog (Session& s, std::function<void (const juce::String&)> show)
    : session (s), showMessage (std::move (show))
{
    auto* device = session.engine().getDeviceManager().deviceManager.getCurrentAudioDevice();

    if (device != nullptr)
    {
        auto outs = device->getOutputChannelNames();
        auto ins = device->getInputChannelNames();

        for (int i = 0; i < outs.size(); ++i)
            outputBox.addItem ("Output " + juce::String (i + 1) + "  " + outs[i], i + 1);

        for (int i = 0; i < ins.size(); ++i)
            inputBox.addItem ("Input " + juce::String (i + 1) + "  " + ins[i], i + 1);

        outputBox.setSelectedId (1);
        inputBox.setSelectedId (1);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &outputBox, &inputBox, &startButton, &applyButton })
        addAndMakeVisible (c);

    addAndMakeVisible (offsetCaption);
    addAndMakeVisible (offsetValue);
    offsetCaption.setText ("Recording offset (ms earlier)", juce::dontSendNotification);
    offsetValue.setEditable (true, true);
    offsetValue.setJustificationType (juce::Justification::centredRight);
    offsetValue.setColour (juce::Label::backgroundColourId, colours::well);
    offsetValue.setColour (juce::Label::outlineColourId, colours::line);
    offsetValue.setFont (fonts::mono (13.0f));
    offsetValue.setText (juce::String (session.recordingOffsetMs(), 1), juce::dontSendNotification);
    offsetValue.setTooltip ("Filled in by measuring. You can also type your own value and press Apply.");
    offsetValue.onTextChange = [this] { applyButton.setEnabled (true); };

    startButton.onClick = [this] { startMeasuring(); };
    applyButton.onClick = [this] { apply(); };
    applyButton.setEnabled (false);
    startButton.setEnabled (device != nullptr);

    setSize (480, 370);
}

int CalibrationDialog::positionOf (int deviceChannel, const juce::BigInteger& active)
{
    if (! active[deviceChannel])
        return -1;

    int pos = 0;

    for (int ch = 0; ch < deviceChannel; ++ch)
        pos += active[ch] ? 1 : 0;

    return pos;
}

void CalibrationDialog::startMeasuring()
{
    auto& dm = session.engine().getDeviceManager().deviceManager;
    auto* device = dm.getCurrentAudioDevice();

    if (device == nullptr || session.isRecording() || session.isPlaying())
    {
        status = "Stop playback first, and make sure an audio interface is selected.";
        repaint();
        return;
    }

    auto outPos = positionOf (outputBox.getSelectedId() - 1, device->getActiveOutputChannels());
    auto inPos = positionOf (inputBox.getSelectedId() - 1, device->getActiveInputChannels());

    if (outPos < 0 || inPos < 0)
    {
        status = "That input or output is turned off in Audio Settings.";
        repaint();
        return;
    }

    measured.reset();
    applyButton.setEnabled (false);
    startButton.setEnabled (false);
    status = "Measuring... you'll hear five short chirps.";
    repaint();

    // Don't let the chirp come back out through "Hear yourself" and feed back.
    auto wasMonitoring = session.liveMonitoring();
    session.setLiveMonitoring (false);

    probe = std::make_unique<LatencyProbe> (dm, outPos, inPos, device->getCurrentSampleRate());
    juce::Component::SafePointer<CalibrationDialog> safe (this);
    probe->onResult = [safe, wasMonitoring] (std::optional<int> result)
    {
        if (safe == nullptr)
            return;

        safe->session.setLiveMonitoring (wasMonitoring);

        safe->startButton.setEnabled (true);
        safe->measured = result;

        auto* d = safe->session.engine().getDeviceManager().deviceManager.getCurrentAudioDevice();
        auto rate = d != nullptr ? d->getCurrentSampleRate() : 48000.0;
        auto reported = safe->session.engine().getDeviceManager().getRecordAdjustmentSamples();

        if (result)
        {
            safe->status = "Measured " + formatLatency (*result, rate) + ". Your interface reports " + formatLatency (reported, rate)
                         + ", so Tracksmith will correct the other " + formatLatency (*result - reported, rate) + ".";
            safe->applyButton.setEnabled (true);
            safe->offsetValue.setText (juce::String ((*result - reported) * 1000.0 / rate, 1), juce::dontSendNotification);
        }
        else
        {
            safe->status = "Couldn't hear the chirps clearly. Check the cable or hold the headphones closer to the mic, then try again.";
        }

        safe->repaint();
    };
    probe->start();
}

void CalibrationDialog::apply()
{
    auto& dm = session.engine().getDeviceManager();
    auto* device = dm.deviceManager.getCurrentAudioDevice();
    auto previousMs = session.recordingOffsetMs();

    // The offset field holds the measured correction, or whatever the user typed over it.
    if (measured)
        session.applyMeasuredLatency (device != nullptr ? device->getName() : juce::String(), *measured);

    session.setRecordingOffsetMs (offsetValue.getText().retainCharacters ("-0123456789.").getDoubleValue());
    auto newMs = session.recordingOffsetMs();
    auto shiftMs = newMs - previousMs;
    auto takes = session.recordedTakeCount();

    if (takes > 0 && std::abs (shiftMs) >= 0.5)
    {
        juce::Component::SafePointer<CalibrationDialog> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Line up earlier recordings?",
            "New recordings will now land " + juce::String (std::abs (shiftMs), 1) + " ms " + (shiftMs > 0 ? "earlier" : "later")
                + ". Shift your " + juce::String (takes) + " earlier recording(s) the same way so everything lines up? You can undo this.",
            "Shift", "Not now", nullptr,
            juce::ModalCallbackFunction::create ([safe, shiftMs] (int r)
            {
                if (safe != nullptr && r == 1)
                    safe->session.shiftRecordedTakes (te::TimeDuration::fromSeconds (-shiftMs / 1000.0));
            }));
    }

    if (showMessage)
        showMessage ("Latency calibrated. New recordings now line up with what you heard.");

    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
        dw->exitModalState (1);
}

void CalibrationDialog::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    auto r = getLocalBounds().reduced (20);

    g.setColour (colours::text);
    g.setFont (fonts::ui (16.0f, fonts::Weight::semibold));
    g.drawText ("Measure your real latency", r.removeFromTop (24), juce::Justification::centredLeft);
    r.removeFromTop (6);

    g.setColour (colours::dim);
    g.setFont (fonts::ui (12.5f));
    g.drawFittedText ("Either connect a cable from an output of your interface to an input, or put your headphones "
                      "right against a microphone plugged into the interface. Turn the volume to a comfortable level.",
                      r.removeFromTop (54), juce::Justification::topLeft, 3, 1.0f);

    r.removeFromTop (92); // pickers and button

    auto box = r.removeFromTop (78).toFloat();
    g.setColour (colours::raised);
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (measured ? colours::text : colours::dim);
    g.setFont (fonts::ui (12.5f, fonts::Weight::medium));
    g.drawFittedText (status, box.reduced (12, 8).toNearestInt(), juce::Justification::centredLeft, 4, 1.0f);
}

void CalibrationDialog::resized()
{
    auto r = getLocalBounds().reduced (20);
    r.removeFromTop (24 + 6 + 54);

    auto row1 = r.removeFromTop (26);
    outputBox.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 6));
    row1.removeFromLeft (12);
    inputBox.setBounds (row1);

    r.removeFromTop (14);
    startButton.setBounds (r.removeFromTop (30).removeFromLeft (120));
    r.removeFromTop (22 + 78 + 14);
    auto row = r.removeFromTop (30);
    applyButton.setBounds (row.removeFromRight (120));
    row.removeFromRight (12);
    offsetValue.setBounds (row.removeFromRight (70).reduced (0, 3));
    offsetCaption.setBounds (row);
}
}
