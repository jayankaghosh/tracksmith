#include "Selection.h"

namespace ts
{
void Selection::set (int newTrack, te::EditItemID newClip)
{
    if (newTrack == track && newClip == clip)
        return;

    track = newTrack;
    clip = newClip;
    sendChangeMessage();
}

void Selection::selectTrack (int index)                         { set (index, {}); }
void Selection::selectClip (te::EditItemID c, int trackIndex)   { set (trackIndex, c); }
void Selection::clear()                                         { set (-1, {}); }

void Selection::tracksChanged (int numTracks)
{
    if (track >= numTracks)
        clear();
}
}
