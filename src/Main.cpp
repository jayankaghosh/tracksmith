#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "core/ProjectFolder.h"
#include "core/Format.h"
#include "plugins/ScanWorker.h"
#include "ui/SongWindows.h"
#include "ui/StartScreen.h"
#include "ui/KaraokeView.h"
#include "ui/VideoView.h"
#include "ui/SetupWindow.h"
#include "ui/Theme.h"
#include "core/LinuxAudio.h"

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
       #if JUCE_LINUX
        requestLowPipeWireLatency();
       #endif
        engine = createEngine ("Tracksmith");
       #if JUCE_LINUX
        preferJackOnce (engine->getDeviceManager().deviceManager, *properties.getUserSettings());
       #endif
        useLowLatencyBufferOnce();
        context = std::make_unique<AppContext> (*engine, properties);
        context->openSetup = [this] { showSetup(); };
        context->switchToVideo = [this] { switchTo (StartScreen::Mode::video); };
        context->videoOpen = [this] { return video != nullptr; };
        showStart();

        // The first time, and whenever something is still missing until it has been seen once.
        if (! SetupPanel::everythingReady() && ! properties.getUserSettings()->getBoolValue ("setupSeen"))
            showSetup();
    }

    void shutdown() override
    {
        setupWindow = nullptr;
        startWindow = nullptr;
        karaoke = nullptr;   // saves its song
        video = nullptr;     // saves its project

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
        if (context == nullptr || ProjectFolder::songsIn (commandLine).isEmpty())
            return;

        // A song double-clicked in Finder opens in Studio, whatever was showing.
        if (windows == nullptr)
        {
            startWindow = nullptr;
            windows = std::make_unique<SongWindows> (*context);
            context->switchToKaraoke = [this] { switchTo (StartScreen::Mode::karaoke); };
        }

        // Each song double-clicked in Finder opens in its own window (or comes forward if it's open).
        for (auto& song : ProjectFolder::songsIn (commandLine))
        {
            ProjectFolder folder;

            if (ProjectFolder::open (song, folder).wasOk())
                windows->open (folder);
        }
    }

private:
    void showSetup()
    {
        if (setupWindow != nullptr)
        {
            setupWindow->toFront (true);
            return;
        }

        setupWindow = std::make_unique<SetupWindow>();
        setupWindow->onClosed = [this]
        {
            setupWindow = nullptr;
            properties.getUserSettings()->setValue ("setupSeen", true);
            properties.saveIfNeeded();
        };
    }

    void showStart()
    {
        startWindow = std::make_unique<StartWindow> ([this] (StartScreen::Mode mode) { switchTo (mode); },
                                                     [this] { showSetup(); });
    }

    /** Opens Studio, Karaoke or Video in its own window, or brings it forward; the others stay open.
        Called from buttons inside windows, so it happens just after the click. */
    void switchTo (StartScreen::Mode mode)
    {
        juce::MessageManager::callAsync ([this, mode]
        {
            startWindow = nullptr;

            if (mode == StartScreen::Mode::studio)
            {
                if (windows == nullptr)
                {
                    windows = std::make_unique<SongWindows> (*context);
                    context->switchToKaraoke = [this] { switchTo (StartScreen::Mode::karaoke); };
                    windows->openStartupSongs();
                }
                else
                {
                    windows->toFront();
                }

                return;
            }

            if (mode == StartScreen::Mode::video)
            {
                showVideo();
                return;
            }

            if (karaoke != nullptr)
            {
                karaoke->toFront (true);
                return;
            }

            context->karaokeOpen = [this] { return karaoke != nullptr; };
            karaoke = std::make_unique<KaraokeWindow> (*context);
            karaoke->onSwitchToStudio = [this] { switchTo (StartScreen::Mode::studio); };
            karaoke->onClose = [this]
            {
                // With song windows or Video open, only Karaoke closes; on its own, closing it quits.
                if ((windows == nullptr || windows->size() == 0) && video == nullptr)
                {
                    systemRequestedQuit();
                    return;
                }

                if (karaoke->view().isRecording())
                    return;   // the take finishes first

                juce::MessageManager::callAsync ([this] { karaoke = nullptr; });   // saves its song
            };
        });
    }

    void showVideo()
    {
        if (video != nullptr)
        {
            video->toFront (true);
            return;
        }

        video = std::make_unique<VideoWindow> (*context);
        video->onSwitchToStudio = [this] { switchTo (StartScreen::Mode::studio); };
        video->onSwitchToKaraoke = [this] { switchTo (StartScreen::Mode::karaoke); };
        video->onClose = [this]
        {
            // With song windows or Karaoke open, only Video closes; on its own, closing it quits.
            if ((windows == nullptr || windows->size() == 0) && karaoke == nullptr)
            {
                systemRequestedQuit();
                return;
            }

            juce::MessageManager::callAsync ([this] { video = nullptr; });   // saves its project
        };
    }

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
    std::unique_ptr<StartWindow> startWindow;
    std::unique_ptr<KaraokeWindow> karaoke;
    std::unique_ptr<VideoWindow> video;
    std::unique_ptr<SetupWindow> setupWindow;
};
}

START_JUCE_APPLICATION (ts::TracksmithApplication)
