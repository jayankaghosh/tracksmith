#include "KaraokeLibrary.h"

namespace ts
{
std::vector<LibrarySong> karaokeLibrary (const juce::File& dir)
{
    std::vector<LibrarySong> songs;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    for (auto& folder : dir.findChildFiles (juce::File::findDirectories, false, "*.tracksmith"))
    {
        auto edit = folder.getChildFile ("Song.tracksmithedit");
        auto backing = folder.getChildFile ("Audio").findChildFiles (juce::File::findFiles, false, "* (backing).wav");

        if (! edit.existsAsFile() || backing.isEmpty())
            continue;   // never finished being prepared

        LibrarySong song { folder, folder.getFileNameWithoutExtension(), 0.0, folder.getChildFile ("Lyrics.lrc").existsAsFile(),
                           edit.getLastModificationTime() };

        if (std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (backing[0])); reader != nullptr && reader->sampleRate > 0)
            song.seconds = (double) reader->lengthInSamples / reader->sampleRate;

        songs.push_back (song);
    }

    std::sort (songs.begin(), songs.end(), [] (auto& a, auto& b) { return a.lastSung > b.lastSung; });
    return songs;
}

std::vector<LibrarySong> filterLibrary (const std::vector<LibrarySong>& songs, const juce::String& search)
{
    std::vector<LibrarySong> out;

    for (auto& s : songs)
        if (search.trim().isEmpty() || s.title.containsIgnoreCase (search.trim()))
            out.push_back (s);

    return out;
}

juce::String whenText (juce::Time t, juce::Time now)
{
    auto days = (int) ((now - t).inDays());

    if (days < 1 && now.getDayOfMonth() == t.getDayOfMonth()) return "today";
    if (days < 2)                                              return "yesterday";
    return juce::String (days) + " days ago";
}
}
