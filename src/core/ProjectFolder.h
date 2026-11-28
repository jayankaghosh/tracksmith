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

    /** Opens an existing project folder (recreating its Audio folder if it went missing).
        The song file inside the folder works too. */
    static juce::Result open (const juce::File& rootOrSongFile, ProjectFolder& out);

    /** The songs among the paths macOS passes when songs are opened from Finder (quoted, space separated). */
    static juce::Array<juce::File> songsIn (const juce::String& paths);

    /** True for a song nobody has named yet ("Untitled", "Untitled 1"...): saving it asks for a name. */
    bool isUntitled() const;

    /** Renames the song where it is. Fails if the name is empty or another song already has it. */
    static juce::Result rename (const ProjectFolder& song, const juce::String& newName, ProjectFolder& out);

    /** Copies the whole song (audio included) to dest (".tracksmith" is added if missing).
        Never replaces an existing song. */
    static juce::Result copyTo (const ProjectFolder& song, const juce::File& dest, ProjectFolder& out);

    /** Moves the whole song to dest, like copyTo but leaving nothing behind. */
    static juce::Result moveTo (const ProjectFolder& song, const juce::File& dest, ProjectFolder& out);

    /** "base", or "base 1", "base 2"... whichever song folder doesn't exist yet in parentDir. */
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
