#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** What the user has selected: one track, and optionally one recording on it. */
class Selection : public juce::ChangeBroadcaster
{
public:
    void selectTrack (int index);
    void selectClip (te::EditItemID clip, int trackIndex);
    void clear();

    /** Drops a selection that points past the last track. */
    void tracksChanged (int numTracks);

    int selectedTrack() const               { return track; }
    te::EditItemID selectedClip() const     { return clip; }
    bool hasTrack() const                   { return track >= 0; }
    bool hasClip() const                    { return clip != te::EditItemID(); }

private:
    void set (int newTrack, te::EditItemID newClip);

    int track = -1;
    te::EditItemID clip;
};
}
