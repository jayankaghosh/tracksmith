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

    for (int n = 2; parentDir.getChildFile (name + folderExtension).exists(); ++n)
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
}
