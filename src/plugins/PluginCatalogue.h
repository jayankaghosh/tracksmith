#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** Which third-party plugins can be used, and finding them.

    The plugins themselves are listed in Tracktion's KnownPluginList (it saves itself). This adds
    what a musician needs around it: a skip list of plugins that failed or crashed while being
    scanned (remembered, and not tried again unless asked), Intel-only plugins recognised from
    their binaries before anything is loaded, extra folders to search, and plugins the user hid.
    Scanning VST3 and AU happens in a separate process (Tracktion's scanner), so a crash there
    only costs that plugin; a marker file catches the rare in-process crash too. */
class PluginCatalogue
{
public:
    PluginCatalogue (te::Engine&, juce::File settingsFile);

    struct Progress { juce::String current; float fraction = 0.0f; };
    struct ScanResult { int found = 0; juce::StringArray skipped, intelOnly; bool cancelled = false; };

    /** Blocking: call it from a background thread. retrySkipped scans the skip list again. */
    ScanResult scan (bool retrySkipped, std::function<bool()> shouldStop = {}, std::function<void (const Progress&)> onProgress = {});

    /** Effects (not instruments) that are found and not hidden, by name. */
    juce::Array<juce::PluginDescription> usableEffects() const;
    juce::Array<juce::PluginDescription> allFound() const;
    std::unique_ptr<juce::PluginDescription> find (const juce::String& identifier) const;

    juce::StringArray skippedFiles() const;
    juce::StringArray intelOnlyFiles() const;

    bool isHidden (const juce::PluginDescription&) const;
    void setHidden (const juce::PluginDescription&, bool);

    juce::Array<juce::File> extraFolders() const;
    void addFolder (const juce::File&);
    void removeFolder (const juce::File&);

    /** Limits scanning to these formats (by name, e.g. "VST3", "AudioUnit"); empty scans all. */
    void setFormatsToScan (juce::StringArray names) { formatsToScan = std::move (names); }

    /** Plugins that crashed the app while a song was loading them; not loaded until retried. */
    bool isBlockedFromLoading (const juce::String& identifier) const;
    juce::StringArray blockedFromLoading() const;
    /** Around loading plugins into a song: if the app dies in between, that plugin is blocked next time. */
    void noteLoading (const juce::String& identifier);
    void loadingFinished();
    static juce::File loadingMarkerFile (const juce::File& settingsFile);

    /** Goes up whenever the lists change (cheap to watch from a timer). */
    int changeCount() const { return changes.load() + engine.getPluginManager().knownPluginList.getNumTypes(); }

    /** Names the plugin being scanned in-process; if the app dies, it is skipped next time. */
    static juce::File scanInProgressFile (const juce::File& settingsFile);

    /** Where the app keeps these settings. */
    static juce::File defaultSettingsFile (te::Engine&);

private:
    juce::StringArray read (const char* key) const;
    void write (const char* key, const juce::StringArray&);

    te::Engine& engine;
    juce::File settingsFile;
    std::unique_ptr<juce::PropertiesFile> settings;
    mutable juce::CriticalSection lock;
    juce::StringArray formatsToScan;
    std::atomic<int> changes { 0 };
};
}
