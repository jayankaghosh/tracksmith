#include "TrackHeader.h"
#include "DrumPanel.h"
#include "drums/DrumKitPlugin.h"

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
    inputBox.getProperties().set ("chip", true);
    deleteButton.setVisible (false);  // shown only while the pointer is over the track
    addMouseListener (&childEvents, true);
    armButton.setTooltip ("Arm for recording");
    soloButton.setTooltip ("Solo");
    muteButton.setTooltip ("Mute");
    inputBox.setTooltip ("Which input of your audio interface this track records");

    deleteButton.onClick = [this] { if (onDeleteRequested) onDeleteRequested (index); };
    tunerButton.onClick = [this] { if (onTunerRequested) onTunerRequested (index, tunerButton); };
    addChildComponent (kitChip);
    kitChip.getProperties().set ("chip", true);
    kitChip.setColour (juce::TextButton::buttonColourId, colours::raised2);
    kitChip.setColour (juce::TextButton::textColourOffId, colours::dim);
    kitChip.setWantsKeyboardFocus (false);
    kitChip.setTooltip ("This drum track's kit");
    kitChip.onClick = [this] { drumui::showKitMenu (session, index, kitChip); };

    addChildComponent (inputLight);
    inputLight.setTooltip ("Your input's level as it arrives. Green is good, amber is loud, and red means it is "
                           "clipping, which sounds like crackling: turn the gain knob on your interface down.");

    addChildComponent (fxBadge);
    fxBadge.setWantsKeyboardFocus (false);
    fxBadge.setTooltip ("Show this track's effects");
    fxBadge.getProperties().set ("chip", true);
    fxBadge.setColour (juce::TextButton::buttonColourId, colours::accent.withAlpha (0.16f));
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
    updateHover();

    // Drum tracks play patterns: no input to pick and nothing to record; the kit shows instead.
    auto drum = session.isDrumTrack (index);
    inputBox.setVisible (! drum);
    armButton.setVisible (! drum);
    kitChip.setVisible (drum);

    if (auto* kit = session.drumKit (index))
        if (auto name = kitDisplayName (kit->getKit()); kitChip.getButtonText() != name)
            kitChip.setButtonText (name);
    tunerButton.setVisible (current.isNotEmpty() && ! session.isDrumTrack (index));
    inputLight.setVisible (current.isNotEmpty() && ! drum);

    if (auto* v = t->getVolumePlugin())
    {
        auto db = v->getVolumeDb();
        volumeText = db <= -59.9f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e dB"))
                                  : juce::String (std::abs (db) < 0.05f ? 0.0f : db, 1) + " dB";
    }

    layoutChips();

    repaint();
}

void TrackHeader::updateInputLight()
{
    auto shown = inputLight.isVisible();
    auto peak = shown ? session.takeInputPeak (index) : 0.0f;
    auto state = inputLightFor (peak);
    auto now = juce::Time::getMillisecondCounterHiRes();

    if (state == InputLight::clipping)
        clipLitUntilMs = now + 3000.0;
    else if (now < clipLitUntilMs)
        state = InputLight::clipping;

    if (state != inputLight.state)
    {
        inputLight.state = state;
        inputLight.repaint();
    }
}

void TrackHeader::InputLightDot::paint (juce::Graphics& g)
{
    auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (8.0f, 8.0f);

    if (state == InputLight::off)
    {
        g.setColour (colours::line);
        g.drawEllipse (dot.reduced (0.5f), 1.0f);
        return;
    }

    auto c = state == InputLight::clipping ? colours::record : state == InputLight::hot ? colours::amber : colours::ok;
    g.setColour (c.withAlpha (0.3f));
    g.fillEllipse (dot.expanded (2.0f));
    g.setColour (c);
    g.fillEllipse (dot);
}

void TrackHeader::paint (juce::Graphics& g)
{
    auto selected = selection.selectedTracks().contains (index);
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

    g.setColour (colours::faint);
    g.setFont (fonts::mono (10.5f, fonts::Weight::medium));
    g.drawText (volumeText, volumeArea, juce::Justification::centredRight);
}

void TrackHeader::updateHover()
{
    // Hidden (and so unclickable) unless the pointer is really over this track: a header rebuilt
    // under a still pointer must not offer an invisible delete button.
    deleteButton.setVisible (isMouseOver (true) && ! session.isRecording());
}

void TrackHeader::mouseEnter (const juce::MouseEvent&)  { updateHover(); }
void TrackHeader::mouseExit (const juce::MouseEvent&)   { updateHover(); }

void TrackHeader::ChildEvents::mouseEnter (const juce::MouseEvent& e) { if (e.eventComponent != &header) header.updateHover(); }
void TrackHeader::ChildEvents::mouseExit (const juce::MouseEvent& e)  { if (e.eventComponent != &header) header.updateHover(); }

void TrackHeader::ChildEvents::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &header.nameLabel)
        header.choose (e.mods);
}

void TrackHeader::ChildEvents::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent == &header.nameLabel && e.mods.isPopupMenu() && header.onMenuRequested)
        header.onMenuRequested (header.index);
}

void TrackHeader::mouseDown (const juce::MouseEvent& e)
{
    choose (e.mods);
}

void TrackHeader::choose (const juce::ModifierKeys& mods)
{
    // Cmd-click adds or removes a track; Shift-click takes every track from the one chosen to this one.
    if (mods.isCommandDown())
        selection.toggleTrack (index);
    else if (mods.isShiftDown() && selection.hasTrack())
        selection.selectTrackRun (selection.selectedTrack(), index);
    else
        selection.selectTrack (index);
}

void TrackHeader::resized()
{
    auto r = getLocalBounds().withTrimmedLeft (3).withTrimmedBottom (1).reduced (12, 10).withTrimmedLeft (1);

    auto top = r.removeFromTop (22);
    deleteButton.setBounds (top.removeFromRight (18).withSizeKeepingCentre (18, 18));
    top.removeFromRight (6);

    for (auto* b : { &muteButton, &soloButton, &armButton })
    {
        b->setBounds (top.removeFromRight (22));
        top.removeFromRight (5);
    }

    nameLabel.setBounds (top.translated (-4, 0));

    r.removeFromTop (10);
    chipRow = r.removeFromTop (22);
    layoutChips();

    meter.setBounds (r.removeFromBottom (3));
}

void TrackHeader::layoutChips()
{
    auto row = chipRow;
    auto font = fonts::ui (11.0f, fonts::Weight::medium);
    if (kitChip.isVisible())
    {
        auto kitWidth = juce::jlimit (60, 118, juce::GlyphArrangement::getStringWidthInt (fonts::mono (10.5f), kitChip.getButtonText()) + 18);
        kitChip.setBounds (row.removeFromLeft (kitWidth));
    }
    else
    {
        auto inputWidth = juce::jlimit (60, 118, juce::GlyphArrangement::getStringWidthInt (font, inputBox.getText()) + 26);
        inputBox.setBounds (row.removeFromLeft (inputWidth));
    }

    if (inputLight.isVisible())
        inputLight.setBounds (row.removeFromLeft (14));

    row.removeFromLeft (6);

    if (fxBadge.isVisible())
    {
        fxBadge.setBounds (row.removeFromLeft (38));
        row.removeFromLeft (6);
    }

    volumeArea = row.removeFromRight (56);

    if (tunerButton.isVisible())
        tunerButton.setBounds (row.removeFromRight (22).withSizeKeepingCentre (22, 22));
}

void TrackHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || e.eventComponent != this)
        return;

    if (onMenuRequested)
        onMenuRequested (index);
}
}
