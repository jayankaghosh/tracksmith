#include "DrumPanel.h"
#include "drums/DrumKitPlugin.h"

namespace ts
{
namespace
{
    te::Clip* findClip (Session& s, te::EditItemID id, int* trackOut = nullptr)
    {
        for (int t = 0; t < s.numTracks(); ++t)
            for (auto* c : s.track (t)->getClips())
                if (c->itemID == id)
                {
                    if (trackOut != nullptr) *trackOut = t;
                    return c;
                }

        return nullptr;
    }

    constexpr int nameColumn = 96;
}

//==============================================================================
namespace drumui
{
    int targetDrumTrack (Session& s, Selection& sel, bool create)
    {
        if (sel.hasTrack() && s.isDrumTrack (sel.selectedTrack()))
            return sel.selectedTrack();

        for (int i = 0; i < s.numTracks(); ++i)
            if (s.isDrumTrack (i))
                return i;

        if (! create || s.isRecording())
            return -1;

        if (auto* t = s.addDrumTrack())
        {
            t->setColour (colours::trackColour (3));
            return s.numTracks() - 1;
        }

        return -1;
    }

    te::TimePosition placeForPattern (Session& s, int trackIndex, te::TimePosition near)
    {
        return s.nextFreeBar (trackIndex, near);
    }

    te::Clip* addStyle (Session& s, Selection& sel, const juce::String& styleId, int trackIndex, te::TimePosition near, juce::String& problem)
    {
        if (s.isRecording())
        {
            problem = "Drums can't be added while recording.";
            return nullptr;
        }

        if (trackIndex < 0 || ! s.isDrumTrack (trackIndex))
            trackIndex = targetDrumTrack (s, sel, false);

        te::Clip* clip = nullptr;

        if (trackIndex < 0)
        {
            // No drum track yet: make one and fill it in a single undo step.
            clip = s.addDrumStyleOnNewTrack (styleId, s.nextFreeBar (-1, near), 4);
            trackIndex = s.numTracks() - 1;

            if (auto* t = s.track (trackIndex); clip != nullptr && t != nullptr)
                t->setColour (colours::trackColour (3));
        }
        else
        {
            clip = s.addDrumStyle (trackIndex, styleId, placeForPattern (s, trackIndex, near), 4);
        }

        if (clip == nullptr)
            problem = "Couldn't add the drums.";

        if (clip != nullptr)
            sel.selectClip (clip->itemID, trackIndex);

        return clip;
    }

    void showKitMenu (Session& s, int trackIndex, juce::Component& anchor)
    {
        auto* kit = s.drumKit (trackIndex);

        if (kit == nullptr)
            return;

        // The anchor (a track header, the step editor or the library) is destroyed before the
        // session, so while it exists the session does too; the kit is found again by its track.
        juce::Component::SafePointer<juce::Component> safe (&anchor);
        auto kitId = kit->getKit();
        auto apply = [safe, &s, trackIndex] (const juce::String& id)
        {
            if (safe != nullptr)
                s.setDrumKit (trackIndex, id);
        };

        juce::PopupMenu m;
        m.addSectionHeader ("Drum kit");

        for (auto& [id, name] : builtInKits())
            m.addItem (juce::PopupMenu::Item (name).setTicked (kitId == id).setAction ([apply, id = id] { apply (id); }));

        if (kitId.startsWith ("folder:"))
            m.addItem (juce::PopupMenu::Item (kitDisplayName (kitId)).setTicked (true));

        m.addSeparator();
        m.addItem ("Load a folder of sounds...", [apply]
        {
            static std::unique_ptr<juce::FileChooser> chooser;
            chooser = std::make_unique<juce::FileChooser> ("Choose a folder of drum sounds (kick, snare, hat... in the file names)",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [apply] (const juce::FileChooser& fc)
            {
                if (auto dir = fc.getResult(); dir.isDirectory())
                    apply ("folder:" + dir.getFullPathName());
            });
        });

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor));
    }

    juce::Colour styleColour (int index)
    {
        return colours::trackColour (index % 8);
    }
}

//==============================================================================
class DrumLibrary::StyleList : public juce::Component
{
public:
    explicit StyleList (DrumLibrary& o) : owner (o)
    {
        setSize (SidePanel_width, (int) drumStyles().size() * rowHeight + 8);
    }

    static constexpr int SidePanel_width = 232, rowHeight = 44;

    void paint (juce::Graphics& g) override
    {
        auto& styles = drumStyles();

        for (int i = 0; i < (int) styles.size(); ++i)
        {
            auto r = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
            auto& s = styles[(size_t) i];

            if (i == selected)
            {
                g.setColour (colours::raised2);
                g.fillRoundedRectangle (r.reduced (6, 2).toFloat(), 6.0f);
            }

            auto text = r.reduced (14, 6);
            auto top = text.removeFromTop (text.getHeight() / 2);
            g.setColour (drumui::styleColour (i));
            g.fillRoundedRectangle (top.removeFromLeft (8).withSizeKeepingCentre (7, 7).toFloat(), 2.0f);
            top.removeFromLeft (10);
            text.removeFromLeft (18);

            g.setColour (colours::faint);
            g.setFont (fonts::mono (10.5f, fonts::Weight::medium));
            g.drawText (juce::String (s.tempo) + " bpm", top, juce::Justification::centredRight);
            g.setColour (colours::text);
            g.setFont (fonts::ui (12.0f, fonts::Weight::medium));
            g.drawText (s.name, top, juce::Justification::centredLeft, true);
            g.setColour (colours::faint);
            g.setFont (fonts::ui (10.5f));
            g.drawText (s.description, text, juce::Justification::centredLeft, true);
        }
    }

    int rowAt (int y) const { auto i = y / rowHeight; return juce::isPositiveAndBelow (i, (int) drumStyles().size()) ? i : -1; }

    void mouseDown (const juce::MouseEvent& e) override { selected = rowAt (e.y); repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto i = rowAt (e.y);

        if (i < 0)
            return;

        juce::String problem;
        auto& s = owner.session;

        if (drumui::addStyle (s, owner.selection, drumStyles()[(size_t) i].id, -1, s.position(), problem) == nullptr)
        {
            if (owner.onMessage) owner.onMessage (problem);
        }
        else if (owner.onPatternAdded)
        {
            owner.onPatternAdded();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (selected < 0 || e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
                container->startDragging ("drumstyle:" + drumStyles()[(size_t) selected].id, this);
    }

    DrumLibrary& owner;
    int selected = -1;
};

DrumLibrary::DrumLibrary (Session& s, Selection& sel) : session (s), selection (sel)
{
    list = std::make_unique<StyleList> (*this);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);

    addChildComponent (addTrackButton);
    addTrackButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    addTrackButton.setWantsKeyboardFocus (false);
    addTrackButton.onClick = [this]
    {
        if (drumui::targetDrumTrack (session, selection, true) < 0 && onMessage)
            onMessage ("Drum tracks can't be added while recording.");
        timerCallback();
    };

    addChildComponent (kitButton);
    kitButton.setWantsKeyboardFocus (false);
    kitButton.setTooltip ("The drum track's kit");
    kitButton.onClick = [this]
    {
        auto t = drumui::targetDrumTrack (session, selection, false);
        if (t >= 0) drumui::showKitMenu (session, t, kitButton);
    };

    startTimerHz (5);
    timerCallback();
}

DrumLibrary::~DrumLibrary()
{
    viewport.setViewedComponent (nullptr, false);
}

void DrumLibrary::timerCallback()
{
    auto t = drumui::targetDrumTrack (session, selection, false);
    auto* kit = session.drumKit (t);
    addTrackButton.setVisible (kit == nullptr);
    kitButton.setVisible (kit != nullptr);

    if (kit != nullptr)
    {
        auto label = juce::String ("Kit: ") + kitDisplayName (kit->getKit());
        if (kitButton.getButtonText() != label) kitButton.setButtonText (label);
    }

    if (t != shownTrack)
    {
        shownTrack = t;
        repaint();
    }
}

void DrumLibrary::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (30);
    addTrackButton.setBounds (top);
    kitButton.setBounds (top);
    r.removeFromTop (40);
    viewport.setBounds (r.withTrimmedLeft (-10).withTrimmedRight (-10));
    list->setSize (viewport.getWidth() - 8, list->getHeight());
}

void DrumLibrary::paint (juce::Graphics& g)
{
    auto hint = getLocalBounds().reduced (12, 8).withTrimmedTop (34).withHeight (36);
    g.setColour (colours::faint);
    g.setFont (fonts::ui (11.0f));
    g.drawFittedText ("Double-click a style to add four bars at the playhead, or drag it onto the timeline.",
                      hint, juce::Justification::centredLeft, 2, 1.0f);
}

//==============================================================================
class StepEditor::Grid : public juce::Component
{
public:
    explicit Grid (StepEditor& o) : owner (o) {}

    int cellWidth() const    { return pattern.has_value() ? juce::jmax (14, getParentWidth() / juce::jmax (1, pattern->numSteps())) : 14; }
    int rowHeight() const    { return juce::jmax (10, getHeight() / numDrumVoices); }

    void setPattern (std::optional<DrumPattern> p, juce::Colour c)
    {
        pattern = std::move (p);
        colour = c;
        setSize (pattern.has_value() ? pattern->numSteps() * cellWidth() : 0, getHeight());
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (! pattern.has_value())
            return;

        auto cw = cellWidth(), rh = rowHeight();
        auto& p = *pattern;
        auto clip = g.getClipBounds();
        auto first = juce::jmax (0, clip.getX() / cw), last = juce::jmin (p.numSteps() - 1, clip.getRight() / cw);

        for (int s = first; s <= last; ++s)
        {
            // Beats alternate in shade (in 6/8, groups of three eighths: the beats you feel); a stronger line at each bar.
            auto group = (s / p.stepsPerBeat) / (p.beatUnit == 8 && p.beatsPerBar % 3 == 0 ? 3 : 1);
            auto x = s * cw;
            g.setColour ((group % 2 == 0) ? colours::raised : colours::panel);
            g.fillRect (x, 0, cw, rh * numDrumVoices);

            if (s == playingStep)
            {
                g.setColour (colours::pink.withAlpha (0.12f));
                g.fillRect (x, 0, cw, rh * numDrumVoices);
            }

            for (int v = 0; v < numDrumVoices; ++v)
            {
                auto cell = juce::Rectangle<int> (x, v * rh, cw, rh).reduced (2, 2).toFloat();
                auto vel = p.velocity ((DrumVoice) v, s);

                if (vel <= 0)
                {
                    g.setColour (colours::line.withAlpha (0.6f));
                    g.fillRoundedRectangle (cell, 2.5f);
                    continue;
                }

                // Height and strength show how hard the hit is.
                auto strength = (float) vel / 127.0f;
                g.setColour (colour.withAlpha (0.25f));
                g.fillRoundedRectangle (cell, 2.5f);
                g.setColour (colour.withAlpha (0.45f + 0.55f * strength));
                g.fillRoundedRectangle (cell.withTop (cell.getBottom() - cell.getHeight() * (0.35f + 0.65f * strength)), 2.5f);

                if (vel >= 120)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.8f));
                    g.drawRoundedRectangle (cell, 2.5f, 1.0f);
                }
            }
        }

        for (int s = 0; s <= p.numSteps(); s += p.stepsPerBeat)
        {
            auto bar = s % (p.stepsPerBeat * p.beatsPerBar) == 0;
            g.setColour (bar ? colours::line2.brighter (0.3f) : colours::line2);
            g.fillRect (s * cw - (bar ? 1 : 0), 0, bar ? 2 : 1, rh * numDrumVoices);
        }
    }

    std::pair<int, int> cellAt (juce::Point<int> pt) const
    {
        return { pt.y / rowHeight(), pt.x / cellWidth() };
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! pattern.has_value())
            return;

        auto [v, s] = cellAt (e.getPosition());

        if (! juce::isPositiveAndBelow (v, numDrumVoices) || ! juce::isPositiveAndBelow (s, pattern->numSteps()))
            return;

        auto current = pattern->velocity ((DrumVoice) v, s);

        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addSectionHeader (drumVoiceName ((DrumVoice) v));

            for (auto [name, vel] : { std::pair { "Accent", 124 }, { "Normal", 100 }, { "Soft", 72 }, { "Ghost", 44 }, { "Off", 0 } })
                m.addItem (juce::PopupMenu::Item (name).setTicked (current == vel)
                               .setAction ([this, v = v, s = s, vel = vel] { setCell (v, s, vel, true); }));

            m.showMenuAsync ({});
            return;
        }

        if (e.mods.isShiftDown() && current > 0)
        {
            // Shift-click steps through the loudness levels.
            auto next = current >= 120 ? 44 : current >= 100 ? 124 : current >= 72 ? 100 : 72;
            setCell (v, s, next, true);
            return;
        }

        paintValue = current > 0 ? 0 : 100;
        paintRow = v;
        owner.lockedClip = owner.editedClip() != nullptr ? owner.editedClip()->itemID : te::EditItemID();
        owner.session.beginGesture (paintValue > 0 ? "Add drum hits" : "Remove drum hits");
        painting = true;
        setCell (v, s, paintValue, false);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! painting)
            return;

        auto [v, s] = cellAt (e.getPosition());
        juce::ignoreUnused (v);

        if (juce::isPositiveAndBelow (s, pattern->numSteps()) && pattern->velocity ((DrumVoice) paintRow, s) != paintValue)
            setCell (paintRow, s, paintValue, false);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (painting)
            owner.session.endGesture();

        painting = false;
        owner.lockedClip = {};
    }

    void setCell (int v, int s, int vel, bool ownStep)
    {
        auto p = *pattern;
        p.set ((DrumVoice) v, s, vel);
        pattern = p;

        if (vel > 0)
            if (auto* clip = owner.editedClip())
                if (auto* kit = owner.session.drumKit (owner.session.trackIndexOf (*clip)))
                    kit->audition ((DrumVoice) v, vel);

        juce::ignoreUnused (ownStep);
        owner.apply (p);   // inside a paint stroke the whole stroke is one undo step
        repaint();
    }

    StepEditor& owner;
    std::optional<DrumPattern> pattern;
    juce::Colour colour = colours::accent;
    bool painting = false;
    int paintValue = 0, paintRow = 0, playingStep = -1;
};

//==============================================================================
StepEditor::StepEditor (Session& s, Selection& sel) : session (s), selection (sel)
{
    grid = std::make_unique<Grid> (*this);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (grid.get(), false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (8);

    for (auto* b : { &steps16, &steps32 })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (false);
        b->setWantsKeyboardFocus (false);
        b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
    }

    steps16.setTooltip ("Sixteen steps per bar (sixteenth notes)");
    steps32.setTooltip ("Thirty-two steps per bar (for fast hats and rolls)");
    steps16.onClick = [this] { if (auto* c = editedClip()) if (auto p = session.drumPattern (*c)) { session.beginGesture ("Steps"); apply (p->withStepsPerBeat (p->stepsPerBeatFor (16))); session.endGesture(); } };
    steps32.onClick = [this] { if (auto* c = editedClip()) if (auto p = session.drumPattern (*c)) { session.beginGesture ("Steps"); apply (p->withStepsPerBeat (p->stepsPerBeatFor (32))); session.endGesture(); } };

    addAndMakeVisible (barsBox);
    barsBox.setWantsKeyboardFocus (false);
    barsBox.setTooltip ("How many bars the pattern has before it repeats");
    for (auto b : { 1, 2, 4, 8 })
        barsBox.addItem (juce::String (b) + (b == 1 ? " bar" : " bars"), b);
    barsBox.onChange = [this]
    {
        if (auto* c = editedClip())
            if (auto p = session.drumPattern (*c); p.has_value() && p->bars != barsBox.getSelectedId())
            {
                session.beginGesture ("Pattern length");
                apply (p->withBars (barsBox.getSelectedId()));
                session.endGesture();
            }
    };

    for (auto* sl : { &swing, &humanize })
    {
        addAndMakeVisible (sl);
        sl->setSliderStyle (juce::Slider::LinearHorizontal);
        sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sl->setRange (0.0, 100.0, 1.0);
        sl->setWantsKeyboardFocus (false);
        sl->onDragStart = [this] { session.beginGesture ("Feel"); };
        sl->onDragEnd = [this] { session.endGesture(); };
        sl->onValueChange = [this, sl]
        {
            if (auto* c = editedClip())
                if (auto p = session.drumPattern (*c))
                {
                    if (sl == &swing) p->swing = (float) swing.getValue() / 100.0f;
                    else              p->humanize = (float) humanize.getValue() / 100.0f;
                    apply (*p);
                }
        };
    }

    swing.setTooltip ("Swing: pushes the off-beats later, from straight to a full shuffle");
    humanize.setTooltip ("Humanize: small changes in timing and loudness, like a real drummer");

    addAndMakeVisible (kitButton);
    kitButton.setWantsKeyboardFocus (false);
    kitButton.getProperties().set ("chip", true);
    kitButton.setColour (juce::TextButton::buttonColourId, colours::raised2);
    kitButton.setColour (juce::TextButton::textColourOffId, colours::dim);
    kitButton.onClick = [this]
    {
        if (auto* c = editedClip())
            drumui::showKitMenu (session, session.trackIndexOf (*c), kitButton);
    };

    addChildComponent (emptyButton);
    emptyButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    emptyButton.setWantsKeyboardFocus (false);
    emptyButton.onClick = [this] { if (onAddDrumTrack) onAddDrumTrack(); };

    startTimerHz (20);
    refreshControls();
}

StepEditor::~StepEditor()
{
    viewport.setViewedComponent (nullptr, false);
}

te::Clip* StepEditor::editedClip() const
{
    // While a stroke is being painted it stays on the clip it started on.
    if (lockedClip != te::EditItemID())
        return findClip (session, lockedClip);

    if (selection.hasClip())
        if (auto* c = findClip (session, selection.selectedClip()); c != nullptr && session.drumPattern (*c))
            return c;

    if (selection.hasTrack() && session.isDrumTrack (selection.selectedTrack()))
    {
        auto clips = session.track (selection.selectedTrack())->getClips();

        for (auto* c : clips)
            if (c->getPosition().time.contains (session.position()) && session.drumPattern (*c))
                return c;

        for (auto* c : clips)
            if (session.drumPattern (*c))
                return c;
    }

    return nullptr;
}

void StepEditor::apply (const DrumPattern& p)
{
    if (auto* c = editedClip())
        session.setDrumPattern (*c, p);

    refreshControls();
}

void StepEditor::refreshControls()
{
    auto* c = editedClip();
    auto p = c != nullptr ? session.drumPattern (*c) : std::nullopt;
    auto has = p.has_value();

    for (auto* comp : std::initializer_list<juce::Component*> { &steps16, &steps32, &barsBox, &swing, &humanize, &kitButton, &viewport })
        comp->setVisible (has);

    emptyButton.setVisible (! has && drumui::targetDrumTrack (session, selection, false) < 0);

    if (has)
    {
        steps16.setToggleState (p->stepsPerBeat == p->stepsPerBeatFor (16), juce::dontSendNotification);
        steps32.setToggleState (p->stepsPerBeat == p->stepsPerBeatFor (32), juce::dontSendNotification);
        if (barsBox.indexOfItemId (p->bars) < 0)
            barsBox.addItem (juce::String (p->bars) + " bars", p->bars);

        barsBox.setSelectedId (p->bars, juce::dontSendNotification);

        if (! swing.isMouseButtonDown())    swing.setValue (p->swing * 100.0, juce::dontSendNotification);
        if (! humanize.isMouseButtonDown()) humanize.setValue (p->humanize * 100.0, juce::dontSendNotification);

        if (auto* kit = session.drumKit (session.trackIndexOf (*c)))
            kitButton.setButtonText (kitDisplayName (kit->getKit()));

        auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack());
        grid->setPattern (p, t != nullptr ? t->getColour() : colours::accent);
    }
    else
    {
        grid->setPattern (std::nullopt, colours::accent);
    }

    shownClip = c != nullptr ? c->itemID : te::EditItemID();
    shownState = has ? p->toString() : juce::String();
    resized();
    repaint();
}

void StepEditor::timerCallback()
{
    if (! isShowing() || grid->painting)
        return;

    auto* c = editedClip();
    auto p = c != nullptr ? session.drumPattern (*c) : std::nullopt;
    auto state = p.has_value() ? p->toString() : juce::String();

    auto id = c != nullptr ? c->itemID : te::EditItemID();

    if (id != shownClip && c != nullptr && selection.selectedClip() == id && onDrumClipChosen)
        onDrumClipChosen();

    if (id != shownClip || state != shownState)
        refreshControls();

    // Light up the step that is playing.
    auto playing = -1;

    if (c != nullptr && p.has_value() && session.isPlaying() && c->getPosition().time.contains (session.position()))
    {
        auto beat = c->getContentBeatAtTime (session.position()).inBeats();
        playing = (int) std::floor (std::fmod (beat, p->lengthBeats()) * p->stepsPerBeat);
    }

    if (playing != grid->playingStep)
    {
        auto column = [this] (int step) { return juce::Rectangle<int> (step * grid->cellWidth(), 0, grid->cellWidth(), grid->getHeight()); };
        if (grid->playingStep >= 0) grid->repaint (column (grid->playingStep));
        grid->playingStep = playing;
        if (playing >= 0) grid->repaint (column (playing));
    }
}

void StepEditor::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    header = r.removeFromTop (26);
    auto h = header;

    kitButton.setBounds (h.removeFromRight (130).withSizeKeepingCentre (130, 22));
    h.removeFromRight (16);
    humanize.setBounds (h.removeFromRight (90));
    humanizeLabel = h.removeFromRight (72);
    h.removeFromRight (12);
    swing.setBounds (h.removeFromRight (90));
    swingLabel = h.removeFromRight (48);
    h.removeFromRight (16);
    barsBox.setBounds (h.removeFromRight (84).withSizeKeepingCentre (84, 22));
    h.removeFromRight (10);
    steps32.setBounds (h.removeFromRight (34).withSizeKeepingCentre (34, 22));
    h.removeFromRight (2);
    steps16.setBounds (h.removeFromRight (34).withSizeKeepingCentre (34, 22));

    r.removeFromTop (8);
    emptyButton.setBounds (r.withSizeKeepingCentre (180, 30));
    viewport.setBounds (r.withTrimmedLeft (nameColumn));
    grid->setSize (grid->pattern.has_value() ? grid->pattern->numSteps() * grid->cellWidth() : 0,
                   r.getHeight() - (viewport.getHorizontalScrollBar().isVisible() ? 8 : 0));
}

void StepEditor::mouseDown (const juce::MouseEvent& e)
{
    // Clicking a sound's name plays it.
    auto rows = viewport.getBounds().withX (0).withWidth (nameColumn);

    if (auto* c = editedClip(); c != nullptr && rows.contains (e.getPosition()))
        if (auto v = (e.y - rows.getY()) / grid->rowHeight(); juce::isPositiveAndBelow (v, numDrumVoices))
            if (auto* kit = session.drumKit (session.trackIndexOf (*c)))
                kit->audition ((DrumVoice) v, 110);
}

void StepEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    auto* c = editedClip();

    if (c == nullptr)
    {
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.5f));
        auto text = drumui::targetDrumTrack (session, selection, false) < 0
                        ? "Drums play on a drum track. Add one, then pick a style in the Drums tab on the right."
                        : "Select a drum pattern on the timeline to edit its steps, or double-click a style in the Drums tab.";
        g.drawText (text, getLocalBounds().withTrimmedBottom (getHeight() / 2 - 30), juce::Justification::centredBottom);
        return;
    }

    // Header: the pattern's name and the labels beside the sliders.
    g.setColour (colours::text);
    g.setFont (fonts::ui (12.5f, fonts::Weight::semibold));
    g.drawText (c->getName(), header.withRight (steps16.getX() - 10), juce::Justification::centredLeft, true);
    g.setColour (colours::faint);
    g.setFont (fonts::caps (8.5f));
    g.drawText ("SWING", swingLabel, juce::Justification::centredRight);
    g.drawText ("HUMANIZE", humanizeLabel, juce::Justification::centredRight);

    // Sound names: click to hear one.
    auto rows = viewport.getBounds().withX (12).withWidth (nameColumn - 8);
    auto rh = grid->rowHeight();
    g.setFont (fonts::ui (11.0f, fonts::Weight::medium));

    for (int v = 0; v < numDrumVoices; ++v)
    {
        g.setColour (colours::dim);
        g.drawText (drumVoiceName ((DrumVoice) v), rows.getX(), rows.getY() + v * rh, rows.getWidth(), rh, juce::Justification::centredLeft, true);
    }
}
}
