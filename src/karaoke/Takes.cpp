#include "Takes.h"

namespace ts
{
namespace
{
    const juce::String base = "Your vocal", prefix = "Your vocal - ";

    bool isTake (const juce::String& trackName) { return trackName == base || trackName.startsWith (prefix); }
}

std::vector<Take> karaokeTakes (Session& s)
{
    std::vector<Take> takes;

    for (int i = 0; i < s.numTracks(); ++i)
    {
        auto* t = s.track (i);

        if (t == nullptr || ! isTake (t->getName()))
            continue;

        Take take;
        take.track = i;
        take.name = t->getName() == base ? "Take " + juce::String ((int) takes.size() + 1) : t->getName().fromFirstOccurrenceOf (prefix, false, false);
        take.on = ! t->isMuted (false);

        bool first = true;
        for (auto* c : t->getClips())
        {
            auto range = c->getEditTimeRange();
            take.start = first ? range.getStart().inSeconds() : juce::jmin (take.start, range.getStart().inSeconds());
            take.end = juce::jmax (take.end, range.getEnd().inSeconds());
            first = false;
        }

        takes.push_back (take);
    }

    return takes;
}

int startNewTake (Session& s, const VocalSettings* voice)
{
    if (s.isRecording())
        return -1;

    auto takes = karaokeTakes (s);
    auto input = takes.empty() ? s.availableInputs()[0] : s.trackInput (takes.back().track);
    auto index = takes.empty() ? -1 : takes.back().track;

    if (takes.empty() || takes.back().recorded())
    {
        // Numbered after the takes already there, whatever they've been renamed to.
        auto* t = s.addTrack (prefix + "Take " + juce::String ((int) takes.size() + 1));

        if (t == nullptr)
            return -1;

        index = s.numTracks() - 1;
        s.applyChain (index, "Karaoke Voice");
    }

    // The sound the last take was matched to, heard live while singing this one.
    if (voice != nullptr)
        s.applyVocalSettings (index, *voice);

    // Only the new take records: the others are never recorded over.
    for (auto& take : takes)
        if (take.track != index)
            s.setArmed (take.track, false);

    if (input.isNotEmpty())
        s.setTrackInput (index, input);

    s.setArmed (index, true);
    return index;
}

bool renameTake (Session& s, int track, const juce::String& name)
{
    auto clean = name.trim().replaceCharacters ("\r\n\t", "   ").substring (0, 60);
    auto* t = s.track (track);

    if (clean.isEmpty() || t == nullptr || ! isTake (t->getName()) || s.isRecording())
        return false;

    t->setName (prefix + clean);
    return true;
}

void setTakeOn (Session& s, int track, bool on)
{
    if (auto* t = s.track (track); t != nullptr && isTake (t->getName()))
        t->setMute (! on);
}
}
