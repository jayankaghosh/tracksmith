#include "Selection.h"

namespace ts
{
void Selection::set (int newTrack, te::EditItemID newClip, te::TimeRange newRange)
{
    if (newTrack == track && newClip == clip && newRange == range)
        return;

    track = newTrack;
    clip = newClip;
    range = newRange;
    sendChangeMessage();
}

void Selection::selectTrack (int index)                         { set (index, {}); }
void Selection::selectClip (te::EditItemID c, int trackIndex)   { set (trackIndex, c); }
void Selection::selectRange (te::EditItemID c, int trackIndex, te::TimeRange r) { set (trackIndex, c, r); }
void Selection::clear()                                         { set (-1, {}); }

void Selection::tracksChanged (int numTracks)
{
    if (track >= numTracks)
        clear();
}
}
