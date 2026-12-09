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

    // Several tracks (the first is the one shown in the effects rack).
    void toggleTrack (int index);                         // Cmd-click: in or out
    void selectTrackRun (int from, int to);               // Shift-click: every track between
    void selectAllTracks (int numTracks);
    /** The same part of every track from one to the other (a drag across tracks). */
    void selectArea (int fromTrack, int toTrack, te::TimeRange);
    juce::Array<int> selectedTracks() const { return tracks; }
    bool hasSeveralTracks() const          { return tracks.size() > 1; }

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
    void setTracks (juce::Array<int>, te::EditItemID, te::TimeRange = {});

    int track = -1;
    juce::Array<int> tracks;
    te::EditItemID clip;
    te::TimeRange range;
};
}
