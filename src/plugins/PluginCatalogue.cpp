#include "PluginCatalogue.h"
#include "MachO.h"

namespace ts
{
namespace
{
    constexpr const char* skippedKey = "skipped";
    constexpr const char* intelKey = "intelOnly";
    constexpr const char* hiddenKey = "hidden";
    constexpr const char* foldersKey = "folders";
    constexpr const char* blockedKey = "crashedWhileLoading";
}

PluginCatalogue::PluginCatalogue (te::Engine& e, juce::File file) : engine (e), settingsFile (std::move (file))
{
    juce::PropertiesFile::Options o;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    settingsFile.getParentDirectory().createDirectory();
    settings = std::make_unique<juce::PropertiesFile> (settingsFile, o);

    // A marker left behind means the app died while loading that plugin into a song.
    auto marker = loadingMarkerFile (settingsFile);

    if (auto crashed = marker.loadFileAsString().trim(); crashed.isNotEmpty())
    {
        auto blocked = read (blockedKey);
        blocked.addIfNotAlreadyThere (crashed);
        write (blockedKey, blocked);
    }

    marker.deleteFile();
}

juce::File PluginCatalogue::loadingMarkerFile (const juce::File& s)
{
    return s.getSiblingFile (s.getFileNameWithoutExtension() + " loading.txt");
}

bool PluginCatalogue::isBlockedFromLoading (const juce::String& identifier) const  { return read (blockedKey).contains (identifier); }
juce::StringArray PluginCatalogue::blockedFromLoading() const                     { return read (blockedKey); }
void PluginCatalogue::noteLoading (const juce::String& identifier)                { loadingMarkerFile (settingsFile).replaceWithText (identifier); }
void PluginCatalogue::loadingFinished()                                           { loadingMarkerFile (settingsFile).deleteFile(); }

juce::File PluginCatalogue::scanInProgressFile (const juce::File& s)
{
    return s.getSiblingFile (s.getFileNameWithoutExtension() + " scanning.txt");
}

juce::File PluginCatalogue::defaultSettingsFile (te::Engine& e)
{
    return e.getPropertyStorage().getAppPrefsFolder().getChildFile ("Plugins.settings");
}

juce::StringArray PluginCatalogue::read (const char* key) const
{
    const juce::ScopedLock sl (lock);
    return juce::StringArray::fromLines (settings->getValue (key));
}

void PluginCatalogue::write (const char* key, const juce::StringArray& values)
{
    const juce::ScopedLock sl (lock);
    juce::StringArray clean (values);
    clean.removeEmptyStrings();
    clean.removeDuplicates (false);
    settings->setValue (key, clean.joinIntoString ("\n"));
    settings->saveIfNeeded();
    ++changes;
}

juce::StringArray PluginCatalogue::skippedFiles() const    { return read (skippedKey); }
juce::StringArray PluginCatalogue::intelOnlyFiles() const  { return read (intelKey); }

bool PluginCatalogue::isHidden (const juce::PluginDescription& d) const
{
    return read (hiddenKey).contains (d.createIdentifierString());
}

void PluginCatalogue::setHidden (const juce::PluginDescription& d, bool hide)
{
    auto hidden = read (hiddenKey);

    if (hide) hidden.addIfNotAlreadyThere (d.createIdentifierString());
    else      hidden.removeString (d.createIdentifierString());

    write (hiddenKey, hidden);
}

juce::Array<juce::File> PluginCatalogue::extraFolders() const
{
    juce::Array<juce::File> out;

    for (auto& f : read (foldersKey))
        out.addIfNotAlreadyThere (juce::File (f));

    return out;
}

void PluginCatalogue::addFolder (const juce::File& f)
{
    auto folders = read (foldersKey);
    folders.addIfNotAlreadyThere (f.getFullPathName());
    write (foldersKey, folders);
}

void PluginCatalogue::removeFolder (const juce::File& f)
{
    auto folders = read (foldersKey);
    folders.removeString (f.getFullPathName());
    write (foldersKey, folders);

    auto& known = engine.getPluginManager().knownPluginList;

    for (auto& d : known.getTypes())
        if (juce::File::isAbsolutePath (d.fileOrIdentifier) && juce::File (d.fileOrIdentifier).isAChildOf (f))
            known.removeType (d);
}

juce::Array<juce::PluginDescription> PluginCatalogue::allFound() const
{
    auto types = engine.getPluginManager().knownPluginList.getTypes();
    std::sort (types.begin(), types.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return types;
}

juce::Array<juce::PluginDescription> PluginCatalogue::usableEffects() const
{
    auto hidden = read (hiddenKey);
    juce::Array<juce::PluginDescription> out;

    // An effect has to take audio in: instruments and generators (like Apple's speech synthesizer) don't.
    for (auto& d : allFound())
        if (! d.isInstrument && d.numInputChannels > 0 && ! hidden.contains (d.createIdentifierString()))
            out.add (d);

    return out;
}

std::unique_ptr<juce::PluginDescription> PluginCatalogue::find (const juce::String& identifier) const
{
    return engine.getPluginManager().knownPluginList.getTypeForIdentifierString (identifier);
}

PluginCatalogue::ScanResult PluginCatalogue::scan (bool retrySkipped, std::function<bool()> shouldStop, std::function<void (const Progress&)> onProgress)
{
    ScanResult result;
    auto& known = engine.getPluginManager().knownPluginList;
    auto& formats = engine.getPluginManager().pluginFormatManager;
    auto stop = [&] { return shouldStop && shouldStop(); };

    // A plugin named here was being scanned when the app died last time.
    auto marker = scanInProgressFile (settingsFile);
    auto skipped = retrySkipped ? juce::StringArray() : read (skippedKey);

    if (retrySkipped)
    {
        // Tracktion's scanner keeps its own list of plugins that failed; trying again means clearing it too.
        for (auto& id : read (skippedKey))
            known.removeFromBlacklist (id);

        write (blockedKey, {});
    }

    if (auto crashed = marker.loadFileAsString().trim(); crashed.isNotEmpty())
    {
        skipped.addIfNotAlreadyThere (crashed);

        for (auto& d : known.getTypes())
            if (d.fileOrIdentifier == crashed)
                known.removeType (d);
    }

    marker.deleteFile();
    juce::StringArray intelOnly;

    // Everything to look at, per format.
    std::vector<std::pair<juce::AudioPluginFormat*, juce::String>> work;

    for (auto* format : formats.getFormats())
    {
        if (! format->canScanForPlugins() || (! formatsToScan.isEmpty() && ! formatsToScan.contains (format->getName())))
            continue;

        auto paths = format->getDefaultLocationsToSearch();

        for (auto& folder : extraFolders())
            if (folder.isDirectory())
                paths.addIfNotAlreadyThere (folder);

        paths.removeRedundantPaths();
        paths.removeNonExistentPaths();

        for (auto& id : format->searchPathsForPlugins (paths, true, false))
            work.push_back ({ format, id });

        // Plugins that were uninstalled leave the list.
        for (auto& d : known.getTypes())
            if (d.pluginFormatName == format->getName() && ! format->doesPluginStillExist (d))
                known.removeType (d);
    }

    for (size_t i = 0; i < work.size(); ++i)
    {
        if (stop())
        {
            result.cancelled = true;
            break;
        }

        auto [format, id] = work[i];

        if (onProgress)
            onProgress ({ format->getNameOfPluginFromIdentifier (id), (float) i / (float) work.size() });

        if (skipped.contains (id))
            continue;

       #if ! JUCE_LINUX   // Linux plugins are ELF, built for the machine they're installed on
        // An Intel-only binary on Apple Silicon is never loaded.
        if (juce::File::isAbsolutePath (id) && ! runsOnThisMac (juce::File (id)))
        {
            intelOnly.add (id);

            for (auto& d : known.getTypes())
                if (d.fileOrIdentifier == id)
                    known.removeType (d);

            continue;
        }
       #endif

        if (known.isListingUpToDate (id, *format))
            continue;

        marker.replaceWithText (id);
        juce::OwnedArray<juce::PluginDescription> found;
        known.scanAndAddFile (id, false, found, *format);
        marker.deleteFile();

        if (found.isEmpty())
            skipped.addIfNotAlreadyThere (id);
    }

    // A stopped scan only knows part of the picture: keep what was known before as well.
    if (result.cancelled)
        intelOnly.mergeArray (read (intelKey));

    write (skippedKey, skipped);
    write (intelKey, intelOnly);
    known.scanFinished();   // lets Tracktion close its scan helper
    result.skipped = skipped;
    result.intelOnly = intelOnly;
    result.found = usableEffects().size();
    return result;
}
}
