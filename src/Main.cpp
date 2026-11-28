#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "core/ProjectFolder.h"
#include "core/Format.h"
#include "plugins/ScanWorker.h"
#include "ui/SongWindows.h"
#include "ui/Theme.h"

namespace ts
{
class TracksmithApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    /** The plugin scanner starts a second copy of the app to do the scanning. */
    bool moreThanOneInstanceAllowed() override          { return isPluginScanWorkerCommandLine (getCommandLineParameters()); }

    void initialise (const juce::String& commandLine) override
    {
        // Running as the plugin scanner's helper: no window, no Dock icon, no engine, just scanning.
        if (isPluginScanWorkerCommandLine (commandLine))
        {
           #if JUCE_MAC
            juce::Process::setDockIconVisible (false);
           #endif

            if (! startPluginScanWorker (commandLine))
                quit();

            return;
        }

        juce::PropertiesFile::Options options;
        options.applicationName = "Tracksmith";
        options.filenameSuffix = "settings";
        options.folderName = "Tracksmith";
        options.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (options);

        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        engine = createEngine ("Tracksmith");
        useLowLatencyBufferOnce();
        context = std::make_unique<AppContext> (*engine, properties);
        windows = std::make_unique<SongWindows> (*context);
        windows->openStartupSongs();
    }

    void shutdown() override
    {
        if (windows != nullptr)
            windows->closeAll();   // saves every song

        windows = nullptr;
        context = nullptr;
        engine = nullptr;
        properties.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

    /** On macOS this is also how songs double-clicked in Finder arrive. */
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (windows == nullptr)
            return;

        // Each song double-clicked in Finder opens in its own window (or comes forward if it's open).
        for (auto& song : ProjectFolder::songsIn (commandLine))
        {
            ProjectFolder folder;

            if (ProjectFolder::open (song, folder).wasOk())
                windows->open (folder);
        }
    }

private:
    /** Earlier builds (and CoreAudio's default) opened devices at 512 samples, which is clearly
        audible when monitoring. Drop to a low buffer once; after that the user's choice stands. */
    void useLowLatencyBufferOnce()
    {
        auto* settings = properties.getUserSettings();

        if (settings->getBoolValue ("lowLatencyBufferApplied"))
            return;

        auto& dm = engine->getDeviceManager().deviceManager;

        if (auto* device = dm.getCurrentAudioDevice())
        {
            auto setup = dm.getAudioDeviceSetup();
            setup.bufferSize = chooseLowLatencyBufferSize (device->getAvailableBufferSizes());

            if (setup.bufferSize < device->getCurrentBufferSizeSamples())
                dm.setAudioDeviceSetup (setup, true);

            settings->setValue ("lowLatencyBufferApplied", true);
            properties.saveIfNeeded();
        }
    }

    Theme theme;
    juce::ApplicationProperties properties;
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<AppContext> context;
    std::unique_ptr<SongWindows> windows;
};
}

START_JUCE_APPLICATION (ts::TracksmithApplication)
