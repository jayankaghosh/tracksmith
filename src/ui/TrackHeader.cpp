#include "TrackHeader.h"

namespace ts
{
using MonitorMode = te::InputDevice::MonitorMode;

TrackHeader::TrackHeader (Session& s, int i) : session (s), index (i)
{
    addAndMakeVisible (nameLabel);
    nameLabel.setEditable (false, true);
    nameLabel.setFont (fonts::ui (12.5f, fonts::Weight::semibold));
    nameLabel.setMinimumHorizontalScale (1.0f);
    nameLabel.setTooltip ("Double-click to rename");
    nameLabel.onTextChange = [this] { session.renameTrack (index, nameLabel.getText()); };

    for (auto* b : std::initializer_list<juce::Component*> { &armButton, &soloButton, &muteButton, &deleteButton, &monitorButton, &inputBox, &meter })
        addAndMakeVisible (b);

    armButton.setTooltip ("Arm for recording");
    soloButton.setTooltip ("Solo");
    muteButton.setTooltip ("Mute");
    monitorButton.setTooltip ("Hear this input live: Auto (while armed), On, Off");
    inputBox.setTooltip ("Which input of your audio interface this track records");

    deleteButton.onClick = [this] { if (onDeleteRequested) onDeleteRequested (index); };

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
        auto now = session.monitoring (index);
        session.setMonitoring (index, now == MonitorMode::automatic ? MonitorMode::on
                                    : now == MonitorMode::on        ? MonitorMode::off
                                                                    : MonitorMode::automatic);
        refresh();
    };

    soloButton.onClick = [this] { if (auto* t = track()) t->setSolo (! t->isSolo (false)); refresh(); };
    muteButton.onClick = [this] { if (auto* t = track()) t->setMute (! t->isMuted (false)); refresh(); };

    inputBox.onChange = [this]
    {
        auto id = inputBox.getSelectedId();
        session.setTrackInput (index, id > 1 ? listedInputs[id - 2] : juce::String());
        refresh();
    };

    if (auto* t = track())
        if (auto* lm = t->getLevelMeterPlugin())
            meter.attach (&lm->measurer, lm);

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

    auto recording = session.isRecording();
    armButton.setToggleState (session.isArmed (index), juce::dontSendNotification);
    soloButton.setToggleState (t->isSolo (false), juce::dontSendNotification);
    muteButton.setToggleState (t->isMuted (false), juce::dontSendNotification);
    armButton.setEnabled (! recording);
    inputBox.setEnabled (! recording);
    deleteButton.setEnabled (! recording);

    auto mode = session.monitoring (index);
    monitorButton.setButtonText (mode == MonitorMode::automatic ? "Auto" : mode == MonitorMode::on ? "On" : "Off");
    monitorButton.setToggleState (mode == MonitorMode::on, juce::dontSendNotification);

    repaint();
}

void TrackHeader::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);

    if (auto* t = track())
    {
        g.setColour (t->getColour());
        g.fillRect (0, 0, 3, getHeight() - 1);
    }

    g.setColour (colours::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

void TrackHeader::resized()
{
    auto r = getLocalBounds().withTrimmedLeft (3).withTrimmedBottom (1).reduced (10, 8).withTrimmedLeft (1);

    auto top = r.removeFromTop (20);
    deleteButton.setBounds (top.removeFromRight (20));
    top.removeFromRight (6);

    for (auto* b : { &muteButton, &soloButton, &armButton })
    {
        b->setBounds (top.removeFromRight (22));
        top.removeFromRight (4);
    }

    nameLabel.setBounds (top.translated (-4, 0));

    r.removeFromTop (8);
    auto mid = r.removeFromTop (22);
    monitorButton.setBounds (mid.removeFromRight (44));
    mid.removeFromRight (6);
    inputBox.setBounds (mid);

    r.removeFromTop (9);
    meter.setBounds (r.removeFromTop (4));
}

void TrackHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    juce::PopupMenu m;
    m.addItem ("Rename", [this] { nameLabel.showEditor(); });
    m.addItem ("Delete track", ! session.isRecording(), false, [this] { if (onDeleteRequested) onDeleteRequested (index); });
    m.showMenuAsync ({});
}
}
