#pragma once

#include "TrackHeader.h"
#include "core/TimelineView.h"
#include "core/Selection.h"

namespace ts
{
/** The timeline: a "Tracks" corner and bar ruler on top, then one row per track (header on the
    left, lane with recordings on the right) and the playhead. */
class ArrangeView : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    public juce::DragAndDropTarget,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    ArrangeView (Session&, Selection&);
    ~ArrangeView() override;

    std::function<void (int trackIndex)> onArmWithoutInput;

    /** Right-click on a recording (clip may be null for empty lane space). */
    std::function<void (te::Clip*, int trackIndex, te::TimePosition)> onContextMenu;
    std::function<void (int trackIndex, juce::Component& anchor)> onTunerRequested;
    std::function<void (const juce::String& message)> onMessage;
    /** An effect or chain from the library dropped on a track ("chain:Vocal" or an effect id). */
    std::function<void (const juce::String& key, int trackIndex)> onEffectDropped;
    std::function<void (int trackIndex)> onShowEffects;
    /** A drum style was dropped and added. */
    std::function<void()> onDrumsAdded;

    // DragAndDropTarget (effects from the library)
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    /** Imports files onto a track at a time (snapped), end to end; trackIndex past the last track
        makes a new track per file. Returns how many were imported. */
    int importFiles (const juce::StringArray& files, int trackIndex, te::TimePosition at);

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    /** Adds a track with the next colour and the next free input. */
    void addTrack();

    /** Starts editing a track's name. */
    void renameTrack (int index) { if (auto* h = headers[index]) h->startRename(); }

    /** Zooms around the playhead (2 = twice as wide). */
    void zoom (double factor);

    /** Scrolls so the playhead is on screen (after jumping to the start or end). */
    void revealPlayhead();

    /** Asks first when the track has recordings. */
    void confirmDeleteTrack (int index);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int rulerHeight = 36;
    static constexpr int trackHeight = 84;

private:
    class Ruler;
    class Lanes;

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildHeaders();
    void layoutRows();

    Session& session;
    Selection& selection;
    TimelineView view;
    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<Lanes> lanes;
    juce::Viewport viewport;
    juce::OwnedArray<TrackHeader> headers;
    IconButton addTrackButton { "Add track (Cmd+T)", icons::plus() };
    juce::ComboBox snapBox;
    int framesSinceHeaderRefresh = 0, framesSinceRepaint = 0;
};
}
