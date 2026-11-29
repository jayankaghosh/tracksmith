#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** What the user has selected: one track, optionally one recording on it, and optionally a part of
    that recording (dragged across, for an effect on just that part). */
class Selection : public juce::ChangeBroadcaster
{
public:
    void selectTrack (int index);
    void selectClip (te::EditItemID clip, int trackIndex);
    /** Part of a recording; an empty range selects just the recording. */
    void selectRange (te::EditItemID clip, int trackIndex, te::TimeRange);
    void clear();

    /** Drops a selection that points past the last track. */
    void tracksChanged (int numTracks);

    int selectedTrack() const               { return track; }
    te::EditItemID selectedClip() const     { return clip; }
    bool hasTrack() const                   { return track >= 0; }
    bool hasClip() const                    { return clip != te::EditItemID(); }
    bool hasRange() const                   { return ! range.isEmpty(); }
    te::TimeRange selectedRange() const     { return range; }

private:
    void set (int newTrack, te::EditItemID newClip, te::TimeRange newRange = {});

    int track = -1;
    te::EditItemID clip;
    te::TimeRange range;
};
}
