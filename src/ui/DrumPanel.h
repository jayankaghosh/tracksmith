#pragma once

#include "Widgets.h"
#include "core/Session.h"
#include "core/Selection.h"
#include "drums/DrumStyles.h"

namespace ts
{
namespace drumui
{
    /** The selected track if it is a drum track, else the first drum track; with `create`, a new
        drum track when there is none. -1 if there is none. */
    int targetDrumTrack (Session&, Selection&, bool create);

    /** Where a new pattern goes: the bar at or before `near`, moved past any pattern already there. */
    te::TimePosition placeForPattern (Session&, int trackIndex, te::TimePosition near);

    /** Adds a four-bar phrase of a style; returns the clip or null (and says why in `problem`). */
    te::Clip* addStyle (Session&, Selection&, const juce::String& styleId, int trackIndex, te::TimePosition near, juce::String& problem);

    /** The kit menu: built-in kits and "Load a folder of sounds...". */
    void showKitMenu (Session&, int trackIndex, juce::Component& anchor, std::unique_ptr<juce::FileChooser>& chooser);

    /** A colour per style for the library dots. */
    juce::Colour styleColour (int index);
}

/** The Drums tab of the side panel: the kit, a button for a drum track, and the twelve styles.
    Double-click a style to add four bars at the playhead; drag one onto the timeline. */
class DrumLibrary : public juce::Component,
                    private juce::Timer
{
public:
    DrumLibrary (Session&, Selection&);
    ~DrumLibrary() override;

    std::function<void (const juce::String&)> onMessage;
    std::function<void()> onPatternAdded;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class StyleList;
    void timerCallback() override;

    Session& session;
    Selection& selection;
    juce::TextButton addTrackButton { "Add a drum track" }, kitButton;
    std::unique_ptr<StyleList> list;
    juce::Viewport viewport;
    std::unique_ptr<juce::FileChooser> chooser;
    int shownTrack = -2;
};

/** The step editor (bottom panel): the selected pattern as a grid of voices by steps. Click to add
    or remove hits (drag to paint), right-click for loudness, click a sound's name to hear it. */
class StepEditor : public juce::Component,
                   private juce::Timer
{
public:
    StepEditor (Session&, Selection&);
    ~StepEditor() override;

    std::function<void()> onAddDrumTrack;
    /** A drum pattern was just selected on the timeline. */
    std::function<void()> onDrumClipChosen;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    /** The clip being edited, if any. */
    te::Clip* editedClip() const;

private:
    class Grid;
    void timerCallback() override;
    void refreshControls();
    void apply (const DrumPattern&);

    Session& session;
    Selection& selection;
    std::unique_ptr<Grid> grid;
    juce::Viewport viewport;
    juce::TextButton steps16 { "16" }, steps32 { "32" }, kitButton, emptyButton { "Add a drum track" };
    juce::ComboBox barsBox;
    juce::Slider swing, humanize;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownState;
    te::EditItemID shownClip;
    juce::Rectangle<int> header, swingLabel, humanizeLabel;
};
}
