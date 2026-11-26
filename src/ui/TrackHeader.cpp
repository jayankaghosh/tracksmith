#include "TrackHeader.h"
#include "Theme.h"

namespace ts
{
using MonitorMode = te::InputDevice::MonitorMode;

TrackHeader::TrackHeader (Session& s, int i) : session (s), index (i)
{
    addAndMakeVisible (nameLabel);
    nameLabel.setEditable (false, true);
    nameLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    nameLabel.onTextChange = [this]
    {
        session.renameTrack (index, nameLabel.getText());
    };

    for (auto* b : { &armButton, &monitorButton, &soloButton, &muteButton, &deleteButton })
        addAndMakeVisible (b);

    deleteButton.setTooltip ("Delete track");
    deleteButton.onClick = [this] { if (onDeleteRequested) onDeleteRequested (index); };

    armButton.setTooltip ("Arm for recording");
    monitorButton.setTooltip ("Hear the input live: Auto (when armed), On, Off");
    soloButton.setTooltip ("Solo");
    muteButton.setTooltip ("Mute");

    armButton.onClick = [this]
    {
        if (session.trackInput (index).isEmpty())
        {
            if (onArmWithoutInput)
                onArmWithoutInput (index);
            return;
        }

        session.setArmed (index, ! session.isArmed (index));
        refresh();
    };

    monitorButton.onClick = [this]
    {
        auto next = session.monitoring (index) == MonitorMode::automatic ? MonitorMode::on
                  : session.monitoring (index) == MonitorMode::on        ? MonitorMode::off
                                                                         : MonitorMode::automatic;
        session.setMonitoring (index, next);
        refresh();
    };

    soloButton.onClick = [this] { if (auto* t = track()) t->setSolo (! t->isSolo (false)); refresh(); };
    muteButton.onClick = [this] { if (auto* t = track()) t->setMute (! t->isMuted (false)); refresh(); };

    addAndMakeVisible (inputBox);
    inputBox.setTooltip ("Which input of your audio interface this track records");
    inputBox.onChange = [this]
    {
        auto id = inputBox.getSelectedId();
        session.setTrackInput (index, id > 1 ? listedInputs[id - 2] : juce::String());
        refresh();
    };

    addAndMakeVisible (volume);
    volume.setRange (-60.0, 6.0, 0.1);
    volume.setDoubleClickReturnValue (true, 0.0);
    volume.setTooltip ("Track volume (double-click for 0 dB)");
    volume.onValueChange = [this]
    {
        if (auto* t = track())
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb ((float) volume.getValue());
    };

    refresh();
}

void TrackHeader::rebuildInputList()
{
    auto inputs = session.availableInputs();

    if (inputs == listedInputs && inputBox.getNumItems() > 0)
        return;

    listedInputs = inputs;
    inputBox.clear (juce::dontSendNotification);
    inputBox.addItem ("No input", 1);

    for (int i = 0; i < listedInputs.size(); ++i)
        inputBox.addItem (listedInputs[i], i + 2);
}

void TrackHeader::refresh()
{
    auto* t = track();

    if (t == nullptr)
        return;

    if (! nameLabel.isBeingEdited())
        nameLabel.setText (t->getName(), juce::dontSendNotification);

    rebuildInputList();
    auto current = session.trackInput (index);
    inputBox.setSelectedId (current.isEmpty() ? 1 : listedInputs.indexOf (current) + 2, juce::dontSendNotification);

    auto armed = session.isArmed (index);
    armButton.setColour (juce::TextButton::buttonColourId, armed ? colours::record : colours::panelLight);

    auto mode = session.monitoring (index);
    monitorButton.setButtonText (mode == MonitorMode::automatic ? "Auto" : mode == MonitorMode::on ? "On" : "Off");

    soloButton.setColour (juce::TextButton::buttonColourId, t->isSolo (false) ? colours::solo : colours::panelLight);
    muteButton.setColour (juce::TextButton::buttonColourId, t->isMuted (false) ? colours::mute : colours::panelLight);

    if (auto* vp = t->getVolumePlugin(); vp != nullptr && ! volume.isMouseButtonDown())
        volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);

    repaint();
}

void TrackHeader::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);

    if (auto* t = track())
    {
        g.setColour (t->getColour());
        g.fillRect (0, 0, 5, getHeight());
    }

    g.setColour (colours::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
}

void TrackHeader::resized()
{
    auto r = getLocalBounds().reduced (10, 6).withTrimmedLeft (4);

    auto top = r.removeFromTop (24);
    deleteButton.setBounds (top.removeFromRight (22));
    top.removeFromRight (4);
    muteButton.setBounds (top.removeFromRight (26));
    top.removeFromRight (4);
    soloButton.setBounds (top.removeFromRight (26));
    top.removeFromRight (4);
    armButton.setBounds (top.removeFromRight (26));
    top.removeFromRight (6);
    nameLabel.setBounds (top);

    r.removeFromTop (5);
    auto mid = r.removeFromTop (24);
    monitorButton.setBounds (mid.removeFromRight (52));
    mid.removeFromRight (6);
    inputBox.setBounds (mid);

    r.removeFromTop (4);
    volume.setBounds (r.removeFromTop (20));
}

void TrackHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    juce::PopupMenu m;
    m.addItem ("Delete track", [this] { if (onDeleteRequested) onDeleteRequested (index); });
    m.showMenuAsync ({});
}
}
