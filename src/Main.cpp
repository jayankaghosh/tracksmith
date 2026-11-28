#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "core/ProjectFolder.h"
#include "core/Format.h"
#include "plugins/ScanWorker.h"
#include "ui/MainWindow.h"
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
        window = std::make_unique<MainWindow> (*engine, properties);
    }

    void shutdown() override
    {
        if (window != nullptr)
            window->content().saveSong (true);

        window = nullptr;
        engine = nullptr;
        properties.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

    /** On macOS this is also how songs double-clicked in Finder arrive. */
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (window == nullptr)
            return;

        if (auto songs = ProjectFolder::songsIn (commandLine); ! songs.isEmpty())
        {
            window->content().openSongFile (songs.getFirst());
            window->toFront (true);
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
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION (ts::TracksmithApplication)
