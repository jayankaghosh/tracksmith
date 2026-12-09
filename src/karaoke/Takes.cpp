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
        auto chain = s.effectsOn (i);
        take.effects = chain.size();
        take.effectsOn = chain.isEmpty() || std::any_of (chain.begin(), chain.end(), [] (auto* p) { return p->isEnabled(); });

        if (auto* v = t->getVolumePlugin())
            take.volumeDb = v->getVolumeDb();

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

int startNewTake (Session& s, int soundOf)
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
        if (soundOf < 0 || ! s.copyEffects (soundOf, index))
            s.applyChain (index, "Vocal");   // Studio's vocal chain
    }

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

void setTakeEffectsOn (Session& s, int track, bool on)
{
    if (auto* t = s.track (track); t != nullptr && isTake (t->getName()))
        for (auto* p : s.effectsOn (track))
            p->setEnabled (on);
}

bool useStudioVoiceIfUntouched (Session& s, int track)
{
    if (track < 0 || s.track (track) == nullptr)
        return false;

    juce::StringArray types;

    for (auto* p : s.effectsOn (track))
        types.add (p->getPluginType().fromFirstOccurrenceOf (".", false, false));

    if (types.joinIntoString (",") != "gate,compressor,deesser,eq,reverb,delay")
        return false;

    for (auto* p : s.effectsOn (track))
        s.removeEffect (*p);

    s.applyChain (track, "Vocal");
    setTakeVolume (s, track, 0.0f);
    return true;
}

void setTakeVolume (Session& s, int track, float db)
{
    if (auto* t = s.track (track); t != nullptr && isTake (t->getName()))
        if (auto* v = t->getVolumePlugin())
            v->setVolumeDb (juce::jlimit (-60.0f, 12.0f, db));
}

void setTakeOn (Session& s, int track, bool on)
{
    if (auto* t = s.track (track); t != nullptr && isTake (t->getName()))
        t->setMute (! on);
}
}
