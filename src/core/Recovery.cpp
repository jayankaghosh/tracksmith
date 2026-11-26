#include "Recovery.h"
#include "WavRepair.h"

namespace ts
{
namespace
{
    juce::Array<juce::File> filesUsedByClips (te::Edit& edit)
    {
        juce::Array<juce::File> used;

        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    used.addIfNotAlreadyThere (wc->getOriginalFile());

        return used;
    }

    int indexOfTrackNamed (Session& s, const juce::String& name)
    {
        for (int i = 0; i < s.numTracks(); ++i)
            if (s.track (i)->getName() == name)
                return i;

        return -1;
    }
}

int recoverOrphanedTakes (Session& session)
{
    auto wavs = session.folder().audioDir().findChildFiles (juce::File::findFiles, false, "*.wav");
    wavs.sort();

    for (auto& f : wavs)
        repairWavHeader (f);

    auto used = filesUsedByClips (session.edit());
    auto editFile = session.folder().editFile();
    auto lastSave = editFile.existsAsFile() ? editFile.getLastModificationTime() : juce::Time();
    int recovered = 0;

    for (auto& f : wavs)
    {
        // Files older than the last save were deliberately left unused (e.g. a deleted clip).
        if (used.contains (f) || f.getLastModificationTime() < lastSave)
            continue;

        auto trackIndex = indexOfTrackNamed (session, "Recovered");

        if (trackIndex < 0)
        {
            session.addTrack ("Recovered");
            trackIndex = session.numTracks() - 1;
        }

        auto* t = session.track (trackIndex);
        auto start = te::TimePosition();

        for (auto* c : t->getClips())
            start = juce::jmax (start, c->getPosition().getEnd());

        if (session.importAudio (trackIndex, f, start) != nullptr)
            ++recovered;
    }

    return recovered;
}
}
