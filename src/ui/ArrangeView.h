#pragma once

#include "TrackHeader.h"
#include "core/TimelineView.h"

namespace ts
{
/** The timeline: a "Tracks" corner and bar ruler on top, then one row per track (header on the
    left, lane with recordings on the right) and the playhead. */
class ArrangeView : public juce::Component,
                    private juce::Timer
{
public:
    explicit ArrangeView (Session&);
    ~ArrangeView() override;

    std::function<void (int trackIndex)> onArmWithoutInput;

    /** Adds a track with the next colour and the next free input. */
    void addTrack();

    /** Deletes the selected recording. Returns false if none is selected. */
    bool deleteSelection();

    /** Asks first when the track has recordings. */
    void confirmDeleteTrack (int index);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int rulerHeight = 28;
    static constexpr int trackHeight = 84;

private:
    class Ruler;
    class Lanes;

    void timerCallback() override;
    void rebuildHeaders();
    void layoutRows();

    Session& session;
    TimelineView view;
    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<Lanes> lanes;
    juce::Viewport viewport;
    juce::OwnedArray<TrackHeader> headers;
    IconButton addTrackButton { "Add track (Cmd+T)", icons::plus() };
    int framesSinceHeaderRefresh = 0, framesSinceRepaint = 0;
};
}
