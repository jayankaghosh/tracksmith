#include "TrackHeader.h"

namespace ts
{
TrackHeader::TrackHeader (Session& s, Selection& sel, int i) : session (s), selection (sel), index (i)
{
    addAndMakeVisible (nameLabel);
    nameLabel.setEditable (false, true);
    nameLabel.setFont (fonts::ui (12.5f, fonts::Weight::semibold));
    nameLabel.setMinimumHorizontalScale (1.0f);
    nameLabel.setTooltip ("Double-click to rename");
    nameLabel.onTextChange = [this] { session.renameTrack (index, nameLabel.getText()); };

    for (auto* b : std::initializer_list<juce::Component*> { &armButton, &soloButton, &muteButton, &deleteButton, &inputBox, &tunerButton, &meter })
        addAndMakeVisible (b);

    inputBox.setWantsKeyboardFocus (false);
    armButton.setTooltip ("Arm for recording");
    soloButton.setTooltip ("Solo");
    muteButton.setTooltip ("Mute");
    inputBox.setTooltip ("Which input of your audio interface this track records");

    deleteButton.onClick = [this] { if (onDeleteRequested) onDeleteRequested (index); };
    tunerButton.onClick = [this] { if (onTunerRequested) onTunerRequested (index, tunerButton); };
    addChildComponent (fxBadge);
    fxBadge.setWantsKeyboardFocus (false);
    fxBadge.setTooltip ("Show this track's effects");
    fxBadge.setColour (juce::TextButton::buttonColourId, colours::accent.withAlpha (0.2f));
    fxBadge.setColour (juce::TextButton::textColourOffId, colours::accent);
    fxBadge.onClick = [this] { if (onShowEffects) onShowEffects (index); };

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
    tunerButton.setEnabled (current.isNotEmpty());

    auto effectCount = session.effectsOn (index).size();
    fxBadge.setButtonText ("FX " + juce::String (effectCount));
    fxBadge.setVisible (effectCount > 0);
    deleteButton.setEnabled (! recording);


    repaint();
}

void TrackHeader::paint (juce::Graphics& g)
{
    auto selected = selection.selectedTrack() == index;
    g.fillAll (selected ? colours::raised : colours::panel);

    if (auto* t = track())
    {
        g.setColour (t->getColour());
        g.fillRect (0, 0, 3, getHeight() - 1);
    }

    g.setColour (colours::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    if (selected)
    {
        g.setColour (colours::accent.withAlpha (0.7f));
        g.drawRect (getLocalBounds().withTrimmedLeft (3).withTrimmedBottom (1), 1);
    }
}

void TrackHeader::mouseDown (const juce::MouseEvent&)
{
    selection.selectTrack (index);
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
    tunerButton.setBounds (mid.removeFromRight (26));
    mid.removeFromRight (4);
    fxBadge.setBounds (mid.removeFromRight (40));
    mid.removeFromRight (4);
    inputBox.setBounds (mid);

    r.removeFromTop (9);
    meter.setBounds (r.removeFromTop (4));
}

void TrackHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    if (onMenuRequested)
        onMenuRequested (index);
}
}
