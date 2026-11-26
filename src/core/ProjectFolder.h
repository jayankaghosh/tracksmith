#pragma once

#include <JuceHeader.h>

namespace ts
{
/** A song on disk: "<Name>.tracksmith/" holding the edit file and an Audio folder. */
struct ProjectFolder
{
    static constexpr const char* folderExtension = ".tracksmith";
    static constexpr const char* editFileName    = "Song.tracksmithedit";
    static constexpr const char* audioDirName    = "Audio";

    juce::File root;

    juce::File editFile() const  { return root.getChildFile (editFileName); }
    juce::File audioDir() const  { return root.getChildFile (audioDirName); }
    juce::String name() const    { return root.getFileNameWithoutExtension(); }

    /** Makes a new, empty project folder inside parentDir. Fails if it already exists. */
    static juce::Result create (const juce::File& parentDir, const juce::String& name, ProjectFolder& out);

    /** Opens an existing project folder (recreating its Audio folder if it went missing). */
    static juce::Result open (const juce::File& root, ProjectFolder& out);

    /** "base", or "base 2", "base 3"... whichever song folder doesn't exist yet in parentDir. */
    static juce::String firstFreeName (const juce::File& parentDir, const juce::String& base);

    /** Where new songs go: ~/Music/Tracksmith */
    static juce::File defaultSongsDir()
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tracksmith");
    }

    /** Turns any user-typed name into something safe to use as a folder name. */
    static juce::String sanitiseName (const juce::String&);
};
}
