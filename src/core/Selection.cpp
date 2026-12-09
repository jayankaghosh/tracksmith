#include "Selection.h"

namespace ts
{
void Selection::set (int newTrack, te::EditItemID newClip, te::TimeRange newRange)
{
    setTracks (newTrack >= 0 ? juce::Array<int> { newTrack } : juce::Array<int>(), newClip, newRange);
}

void Selection::setTracks (juce::Array<int> newTracks, te::EditItemID newClip, te::TimeRange newRange)
{
    newTracks.removeIf ([] (int t) { return t < 0; });
    newTracks.sort();

    for (int i = newTracks.size() - 1; i > 0; --i)
        if (newTracks[i] == newTracks[i - 1])
            newTracks.remove (i);

    auto newTrack = newTracks.isEmpty() ? -1 : newTracks.getFirst();

    if (newTracks == tracks && newTrack == track && newClip == clip && newRange == range)
        return;

    tracks = newTracks;
    track = newTrack;
    clip = newClip;
    range = newRange;
    sendChangeMessage();
}

void Selection::selectTrack (int index)                         { set (index, {}); }
void Selection::selectClip (te::EditItemID c, int trackIndex)   { set (trackIndex, c); }
void Selection::selectRange (te::EditItemID c, int trackIndex, te::TimeRange r) { set (trackIndex, c, r); }
void Selection::clear()                                         { set (-1, {}); }

void Selection::toggleTrack (int index)
{
    auto now = tracks;

    if (now.contains (index)) now.removeFirstMatchingValue (index);
    else                      now.add (index);

    setTracks (now, {});
}

void Selection::selectTrackRun (int from, int to)
{
    juce::Array<int> run;
    for (int t = juce::jmin (from, to); t <= juce::jmax (from, to); ++t)
        run.add (t);
    setTracks (run, {});
}

void Selection::selectAllTracks (int numTracks)
{
    selectTrackRun (0, numTracks - 1);
}

void Selection::selectArea (int fromTrack, int toTrack, te::TimeRange r)
{
    juce::Array<int> run;
    for (int t = juce::jmin (fromTrack, toTrack); t <= juce::jmax (fromTrack, toTrack); ++t)
        run.add (t);
    setTracks (run, {}, r);
}

void Selection::tracksChanged (int numTracks)
{
    if (track >= numTracks)
    {
        auto kept = tracks;
        kept.removeIf ([numTracks] (int t) { return t >= numTracks; });

        if (kept.isEmpty() || clip != te::EditItemID())
            clear();
        else
            setTracks (kept, {}, range);
    }
    else if (! tracks.isEmpty() && tracks.getLast() >= numTracks)
    {
        auto kept = tracks;
        kept.removeIf ([numTracks] (int t) { return t >= numTracks; });
        setTracks (kept, clip, range);
    }
}
}
