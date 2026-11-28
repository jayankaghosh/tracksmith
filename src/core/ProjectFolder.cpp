#include "ProjectFolder.h"

namespace ts
{
juce::String ProjectFolder::sanitiseName (const juce::String& name)
{
    auto cleaned = name.replaceCharacters ("/\\:*?\"<>|", "---------")
                       .removeCharacters ("\r\n\t")
                       .trim();

    while (cleaned.startsWithChar ('.'))
        cleaned = cleaned.substring (1).trimStart();

    return cleaned.isEmpty() ? juce::String ("Untitled") : cleaned;
}

juce::String ProjectFolder::firstFreeName (const juce::File& parentDir, const juce::String& base)
{
    auto clean = sanitiseName (base);
    auto name = clean;

    for (int n = 1; parentDir.getChildFile (name + folderExtension).exists(); ++n)
        name = clean + " " + juce::String (n);

    return name;
}

juce::Result ProjectFolder::create (const juce::File& parentDir, const juce::String& name, ProjectFolder& out)
{
    auto root = parentDir.getChildFile (sanitiseName (name) + folderExtension);

    if (root.exists())
        return juce::Result::fail ("A song called \"" + root.getFileNameWithoutExtension() + "\" already exists.");

    if (auto r = root.createDirectory(); r.failed())
        return r;

    ProjectFolder f { root };

    if (auto r = f.audioDir().createDirectory(); r.failed())
        return r;

    out = f;
    return juce::Result::ok();
}

juce::Result ProjectFolder::open (const juce::File& rootOrSongFile, ProjectFolder& out)
{
    auto root = rootOrSongFile.getFileName() == editFileName ? rootOrSongFile.getParentDirectory() : rootOrSongFile;

    if (! root.isDirectory() || ! root.getFileName().endsWithIgnoreCase (folderExtension))
        return juce::Result::fail (root.getFullPathName() + " is not a Tracksmith song folder.");

    ProjectFolder f { root };

    if (auto r = f.audioDir().createDirectory(); r.failed())
        return r;

    out = f;
    return juce::Result::ok();
}

juce::Array<juce::File> ProjectFolder::songsIn (const juce::String& paths)
{
    juce::Array<juce::File> songs;

    for (auto& p : juce::StringArray::fromTokens (paths, true))
    {
        auto path = p.unquoted();
        ProjectFolder f;

        if (juce::File::isAbsolutePath (path) && open (juce::File (path), f).wasOk())
            songs.addIfNotAlreadyThere (f.root);
    }

    return songs;
}

bool ProjectFolder::isUntitled() const
{
    auto n = name();
    return n == "Untitled" || (n.startsWith ("Untitled ") && n.substring (9).containsOnly ("0123456789") && n.length() > 9);
}

static juce::File songDestination (const juce::File& dest)
{
    return dest.getFileName().endsWithIgnoreCase (ProjectFolder::folderExtension)
             ? dest
             : dest.getSiblingFile (dest.getFileName() + ProjectFolder::folderExtension);
}

juce::Result ProjectFolder::copyTo (const ProjectFolder& song, const juce::File& dest, ProjectFolder& out)
{
    auto target = songDestination (dest);

    if (target.exists())
        return juce::Result::fail ("There is already a song called \"" + target.getFileNameWithoutExtension() + "\" there.");

    if (! song.root.copyDirectoryTo (target))
    {
        target.deleteRecursively();
        return juce::Result::fail ("Couldn't copy the song to " + target.getParentDirectory().getFullPathName()
                                   + ". Check there is free space and that you can write there.");
    }

    return open (target, out);
}

juce::Result ProjectFolder::moveTo (const ProjectFolder& song, const juce::File& dest, ProjectFolder& out)
{
    auto target = songDestination (dest);

    if (target == song.root)
    {
        // The same name, or only its capitals changed (the disk ignores case, so go via another name).
        if (target.getFullPathName() != song.root.getFullPathName())
        {
            auto temp = song.root.getSiblingFile (".renaming-" + juce::Uuid().toString());

            if (! song.root.moveFileTo (temp))
                return juce::Result::fail ("Couldn't rename the song.");

            if (! temp.moveFileTo (target))
            {
                temp.moveFileTo (song.root);
                return juce::Result::fail ("Couldn't rename the song.");
            }
        }

        return open (target, out);
    }

    if (target.exists())
        return juce::Result::fail ("There is already a song called \"" + target.getFileNameWithoutExtension() + "\" there.");

    // A plain rename on the same disk; another disk needs a copy first.
    if (! song.root.moveFileTo (target))
    {
        if (auto r = copyTo (song, target, out); r.failed())
            return r;

        song.root.deleteRecursively();
    }

    return open (target, out);
}

juce::Result ProjectFolder::rename (const ProjectFolder& song, const juce::String& newName, ProjectFolder& out)
{
    if (newName.trim().isEmpty())
        return juce::Result::fail ("Type a name for the song.");

    return moveTo (song, song.root.getSiblingFile (sanitiseName (newName) + folderExtension), out);
}
}
